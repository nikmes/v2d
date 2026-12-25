/*
 * Weak startup defaults. An executable may override these with a strong
 * definition of the same name (see examples/hello_clear).
 */
__attribute__((weak)) unsigned int _newlib_heap_size_user = 32u * 1024u * 1024u;
__attribute__((weak)) const unsigned int sceUserMainThreadStackSize = 1u * 1024u * 1024u;
