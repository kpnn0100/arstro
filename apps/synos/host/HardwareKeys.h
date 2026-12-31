/*
 *  synos-shell — which editing key a key of a real keyboard is, by the name `hardware key` takes (R-TEXT-6).
 *  A key that writes something is not here: SDL sends its text, with the user's own layout applied.
 */
#pragma once
#include <SDL3/SDL_keycode.h>
#include <string>

namespace arstro
{
namespace shell
{
    /** "" = not an editing key. */
    inline std::string hardwareKey(SDL_Keycode key, SDL_Keymod mod)
    {
        const std::string shift = mod & SDL_KMOD_SHIFT ? "shift-" : "";
        switch (key)
        {
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return "enter";
        case SDLK_TAB: return "tab";
        case SDLK_BACKSPACE: return "backspace";
        case SDLK_DELETE: return "delete";
        case SDLK_LEFT: return shift + "left";
        case SDLK_RIGHT: return shift + "right";
        case SDLK_HOME: return shift + "home";
        case SDLK_END: return shift + "end";
        case SDLK_A: return mod & SDL_KMOD_CTRL ? "select-all" : "";
        default: return "";
        }
    }

    /** The same for a terminal, which takes every key that writes nothing by itself (R-TERM-4). F1, F2 and F3
     *  stay the system's, so a keyboard can always leave. "" = SDL sends its text. */
    inline std::string terminalKey(SDL_Keycode key, SDL_Keymod mod)
    {
        // AltGr writes letters on many layouts, and some systems report it as Ctrl+Alt.
        const bool graph = (mod & SDL_KMOD_RALT) || (mod & SDL_KMOD_MODE), ctrl = (mod & SDL_KMOD_CTRL) && !graph, alt = (mod & SDL_KMOD_LALT) && !graph;
        const std::string held = std::string(ctrl ? "ctrl-" : "") + (alt ? "alt-" : "") + (mod & SDL_KMOD_SHIFT ? "shift-" : "");
        switch (key)
        {
        case SDLK_RETURN:
        case SDLK_KP_ENTER: return held + "enter";
        case SDLK_TAB: return held + "tab";
        case SDLK_BACKSPACE: return held + "backspace";
        case SDLK_DELETE: return held + "delete";
        case SDLK_INSERT: return held + "insert";
        case SDLK_ESCAPE: return held + "escape";
        case SDLK_LEFT: return held + "left";
        case SDLK_RIGHT: return held + "right";
        case SDLK_UP: return held + "up";
        case SDLK_DOWN: return held + "down";
        case SDLK_HOME: return held + "home";
        case SDLK_END: return held + "end";
        case SDLK_PAGEUP: return held + "page-up";
        case SDLK_PAGEDOWN: return held + "page-down";
        default: break;
        }
        if (key >= SDLK_F4 && key <= SDLK_F12) return held + "f" + std::to_string(4 + (int)(key - SDLK_F4));
        if (!ctrl && !alt) return "";
        if (key == SDLK_SPACE) return held + "space";
        return key > ' ' && key < 0x7F ? held + (char)key : "";
    }
}
}
