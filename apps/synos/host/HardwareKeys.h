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
}
}
