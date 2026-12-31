#!/usr/bin/env python3
"""A stand-in for Arstro Remote, for the tests: its local socket and the terminal part of its protocol, with
real shells. The person's own remote is never touched.

  remote.py <socket>"""
import fcntl, json, os, pty, select, signal, socket, struct, sys, termios

path = sys.argv[1]
srv = socket.socket(socket.AF_UNIX)
srv.bind(path)
srv.listen(4)
clients, terms = {}, {}


class Term:
    def __init__(self, cols, rows):
        self.out, self.viewers, self.cols, self.rows = b"", set(), cols, rows
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve("/bin/bash", ["bash", "--norc", "--noprofile"], {"TERM": "xterm-256color", "PS1": "$ ", "HOME": "/tmp", "PATH": os.environ["PATH"], "LANG": "C.UTF-8"})
        self.size(cols, rows)

    def size(self, cols, rows):
        self.cols, self.rows = cols, rows
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))


def send(c, kind, payload):
    c.sendall(struct.pack(">BI", kind, len(payload)) + payload)


def js(c, m):
    send(c, 1, json.dumps(m).encode())


def listing():
    return [{"term": i, "cols": t.cols, "rows": t.rows, "viewers": len(t.viewers)} for i, t in sorted(terms.items())]


def changed():
    for c in list(clients):
        js(c, {"ev": "state", "topic": "terminals", "data": listing()})


def end(i):
    t = terms.pop(i)
    try:
        os.kill(t.pid, signal.SIGKILL)
    except OSError:
        pass
    os.waitpid(t.pid, 0)
    os.close(t.fd)
    for v in t.viewers:
        js(v, {"ev": "term.exit", "term": i, "code": 0})
    changed()


def request(c, m):
    op, i, data = m["op"], m.get("term"), {}
    if op.startswith("term.") and op not in ("term.open", "term.list") and i not in terms:
        return js(c, {"id": m["id"], "ok": False, "error": f"no terminal {i}"})
    if op in ("hello", "term.list"):
        data = {"terminals": listing()}
    elif op == "term.open":
        i = next(n for n in range(256) if n not in terms)
        terms[i] = Term(m["cols"], m["rows"])
        terms[i].viewers.add(c)
        data = {"term": i}
    elif op == "term.attach":
        t = terms[i]
        since = m.get("since")
        gap = since is None or since > len(t.out)
        start = 0 if gap else since
        js(c, {"id": m["id"], "ok": True, "data": {"term": i, "start": start, "gap": gap, "replayed": len(t.out) - start, "cols": t.cols, "rows": t.rows}})
        t.viewers.add(c)
        if t.out[start:]:
            send(c, 3, struct.pack(">BQ", i, start) + t.out[start:])
        return changed()
    elif op == "term.resize":
        terms[i].size(m["cols"], m["rows"])
    elif op == "term.close":
        end(i)
    js(c, {"id": m["id"], "ok": True, "data": data})
    if op != "term.list":
        changed()


while True:
    ready = select.select([srv, *clients, *(t.fd for t in terms.values())], [], [])[0]
    for r in ready:
        if r is srv:
            clients[srv.accept()[0]] = b""
        elif r in clients:
            try:
                got = r.recv(65536)
            except OSError:
                got = b""
            if not got:
                del clients[r]
                for t in terms.values():
                    t.viewers.discard(r)
                changed()
                continue
            clients[r] += got
            while len(clients[r]) >= 5:
                kind, n = struct.unpack(">BI", clients[r][:5])
                if len(clients[r]) < 5 + n:
                    break
                p, clients[r] = clients[r][5:5 + n], clients[r][5 + n:]
                if kind == 1:
                    request(r, json.loads(p))
                elif kind == 2 and p[0] in terms:
                    os.write(terms[p[0]].fd, p[1:])
        else:
            for i, t in list(terms.items()):
                if t.fd != r:
                    continue
                try:
                    got = os.read(r, 65536)
                except OSError:
                    got = b""
                if not got:
                    end(i)
                    break
                at = len(t.out)
                t.out += got
                for v in t.viewers:
                    send(v, 3, struct.pack(">BQ", i, at) + got)
