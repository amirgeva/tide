#include "clipboard.h"
#include <SDL2/SDL.h>

struct SDL_Initializer
{
	SDL_Initializer()
	{
		SDL_Init(SDL_INIT_VIDEO);
	}
	~SDL_Initializer()
	{
		SDL_Quit();
	}
};

static SDL_Initializer& initialize_sdl()
{
	static SDL_Initializer sdl_initializer;
	return sdl_initializer;
}

void copy_to_clipboard(const xstring& text)
{
	initialize_sdl();
	SDL_SetClipboardText(text.c_str());
}

xstring paste_from_clipboard()
{
	initialize_sdl();
	char* cstr = SDL_GetClipboardText();
	xstring result = cstr ? xstring(cstr) : xstring();
	SDL_free(cstr);
	return result;
}
