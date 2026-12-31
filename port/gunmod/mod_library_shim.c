/*
 * Tiny per-mod GameDLL entry point.
 *
 * The actual server implementation lives only in libhl_android_<abi>.so.
 * DT_NEEDED makes that library part of this DSO's lookup scope, allowing
 * Xash3D's dlsym(handle, symbol) calls to resolve GameDLL exports without
 * duplicating the implementation or the client library.
 */
__attribute__((visibility("default")))
void GunmodModLibraryShimAnchor(void)
{
}
