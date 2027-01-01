-- synos: the inputs of a sound interface, each a mono input of its own (R-AUDIO-25). Installed by synos-sound-engine.
--
-- PipeWire shows an interface's inputs as ONE source of many channels. Here each socket becomes a mono source beside
-- it, for as long as the interface is plugged in. `alsa.card` and `synos.channel` (1 …) say which socket it is, for a
-- program that opens the card itself.

-- How many of a card's first channels are sockets. An EVO 4 has two; its channels 3 and 4 are what the computer plays.
local sockets = { { "usb%-Audient_EVO4", "EVO 4", 2 } }

-- Not `local`: what only a finished script holds is collected, and the inputs with it.
made = {}

sources = ObjectManager {
  Interest {
    type = "node",
    Constraint { "media.class", "=", "Audio/Source", type = "pw" },
    Constraint { "device.api", "=", "alsa", type = "pw" },
  }
}

sources:connect("object-added", function(_, node)
  local p = node.properties
  local name = p["node.name"]
  for _, s in ipairs(sockets) do
    if name:find(s[1]) then
      local at = {}
      for c in (p["audio.position"] or ""):gmatch("[%w]+") do table.insert(at, c) end
      local mods = {}
      for i = 1, math.min(s[3], #at) do
        local args = string.format([[{
          node.description = "%s Input %d"
          capture.props = {
            node.name = "%s.capture%d" audio.position = [ %s ] stream.dont-remix = true
            target.object = "%s" node.dont-reconnect = true node.passive = true
          }
          playback.props = {
            node.name = "%s.input%d" media.class = "Audio/Source" audio.position = [ MONO ]
            priority.session = 100 alsa.card = "%s" synos.channel = "%d"
          }
        }]], s[2], i, name, i, at[i], name, name, i, tostring(p["alsa.card"] or p["api.alsa.pcm.card"] or ""), i)
        mods[i] = LocalModule("libpipewire-module-loopback", args, {})
      end
      made[node["bound-id"]] = mods
    end
  end
end)

sources:connect("object-removed", function(_, node)
  made[node["bound-id"]] = nil
end)

sources:activate()
