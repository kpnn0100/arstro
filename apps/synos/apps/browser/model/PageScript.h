/*
 *  synos.browser — what runs beside a page, in a world of its own that the page cannot see (R-WEB-4, 5, 7).
 *  It changes nothing in the page but the one choice the user makes in a list. It tells the app:
 *      field   a text field has the focus because the user touched it: its kind, its enter key
 *      nofield none has any more
 *      select  a list to choose from was touched
 *      link    a link was held
 *      title   the page's name, when it changes
 *      full    the page covers everything, or no longer does
 */
#pragma once

namespace arstro
{
namespace browser
{
    inline const char *pageScript()
    {
        return R"JS((() => {
  if (globalThis.synosPick) return;
  const say = o => { try { synosTell(JSON.stringify(o)); } catch (e) {} };
  const first = e => (e.composedPath && e.composedPath()[0]) || e.target;
  const active = () => { let a = document.activeElement; while (a && a.shadowRoot && a.shadowRoot.activeElement) a = a.shadowRoot.activeElement; return a; };
  const typed = new Set(['text', 'search', 'email', 'url', 'tel', 'number', 'password', 'date', 'time', 'month', 'week', 'datetime-local']);
  const writes = e => e && e.nodeType === 1 && !e.disabled && !e.readOnly && (e.localName === 'textarea' || (e.localName === 'input' && typed.has(e.type)) || e.isContentEditable);
  let touched = -1e9, told = false;
  const tell = e => {
    const mode = (e.inputMode || '').toLowerCase(), type = e.localName === 'input' ? e.type : '';
    const kind = type === 'password' ? 'password' : type === 'email' || mode === 'email' ? 'email' : type === 'url' || mode === 'url' ? 'url'
      : ['number', 'tel', 'date', 'time', 'month', 'week', 'datetime-local'].includes(type) || ['numeric', 'decimal', 'tel'].includes(mode) ? 'number' : 'plain';
    const hint = (e.enterKeyHint || '').toLowerCase();
    const enter = type === 'search' || mode === 'search' || hint === 'search' || (e.closest && e.closest('[role=search]')) ? 'search' : hint === 'next' ? 'next' : hint === 'done' || !type ? 'done' : 'go';
    told = true;
    say({ t: 'field', kind, enter });
  };
  const look = () => {
    const a = active();
    if (writes(a)) { if (performance.now() - touched < 1500) tell(a); }
    else if (told) { told = false; say({ t: 'nofield' }); }
  };
  addEventListener('pointerup', e => { if (e.isTrusted) touched = performance.now(); }, true);
  addEventListener('focusin', () => setTimeout(look, 0), true);
  addEventListener('focusout', () => setTimeout(look, 30), true);
  addEventListener('click', e => { if (!e.isTrusted) return; touched = performance.now(); setTimeout(look, 0); }, true);
  addEventListener('resize', () => { const a = active(); if (told && writes(a)) a.scrollIntoView({ block: 'center', behavior: 'instant' }); });
  let list = null;
  addEventListener('mousedown', e => {
    const s = first(e);
    const at = s && s.closest ? s.closest('select') : null;
    if (!at || at.disabled || at.multiple || at.size > 1 || !e.isTrusted) return;
    e.preventDefault();
    list = at;
    const label = at.labels && at.labels[0] ? at.labels[0].innerText : at.getAttribute('aria-label') || '';
    say({ t: 'select', title: label.trim().slice(0, 80), at: at.selectedIndex,
      options: [...at.options].slice(0, 1000).map((o, i) => ({ i, text: (o.label || o.text).trim().slice(0, 200), off: o.disabled || (o.parentElement.localName === 'optgroup' && o.parentElement.disabled) || o.hidden })) });
  }, true);
  globalThis.synosPick = i => {
    if (!list || !list.isConnected || i < 0 || i >= list.options.length || i === list.selectedIndex) return;
    list.selectedIndex = i;
    list.dispatchEvent(new Event('input', { bubbles: true, composed: true }));
    list.dispatchEvent(new Event('change', { bubbles: true }));
  };
  addEventListener('contextmenu', e => {
    const s = first(e), a = s && s.closest ? s.closest('a[href]') : null;
    if (!a || !e.isTrusted || !/^https?:/.test(a.href)) return;
    e.preventDefault();
    say({ t: 'link', url: a.href, text: (a.innerText || '').trim().slice(0, 120) });
  }, true);
  if (self === top) {
    let name = null;
    const named = () => { if (document.title !== name) { name = document.title; say({ t: 'title', text: name.slice(0, 300) }); } };
    const watch = () => { new MutationObserver(named).observe(document.head || document.documentElement, { childList: true, subtree: true, characterData: true }); named(); };
    if (document.readyState === 'loading') addEventListener('DOMContentLoaded', watch); else watch();
    addEventListener('pageshow', e => { if (e.persisted) { name = null; named(); } });
  }
  document.addEventListener('fullscreenchange', () => say({ t: 'full', on: !!document.fullscreenElement }));
})();)JS";
    }
}
}
