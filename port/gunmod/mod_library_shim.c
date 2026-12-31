/*
 * Android Xash3D GameDLL compatibility alias.
 *
 * The alias intentionally contains no GameDLL implementation. Linking it
 * against Featureful's server target records the server library as DT_NEEDED.
 * Android's dlsym(handle, symbol) lookup can then resolve the GameDLL entry
 * points through this dependency tree, while all code remains in libhl.
 */
#if defined(__GNUC__)
__attribute__((visibility("default")))
#endif
void GunmodModLibraryShimAnchor(void)
{
}
