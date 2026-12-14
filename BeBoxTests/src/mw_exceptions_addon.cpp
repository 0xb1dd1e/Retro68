/* Add-on side of the Retro68 cross-image exception probe. */
extern "C" int addon_self(int code)
{
    try { throw code; }
    catch (int caught) { return caught; }
    return -1;
}

extern "C" void addon_throw(int code) { throw code; }

extern "C" int addon_catch(void (*thrower)(int), int code)
{
    try { thrower(code); }
    catch (...) { return code; }
    return -1;
}
