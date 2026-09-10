#include "clipboard.h"

static xstring g_Clipboard;

void copy_to_clipboard(const xstring& text)
{
	g_Clipboard = text;
}

xstring paste_from_clipboard()
{
	return g_Clipboard;
}
