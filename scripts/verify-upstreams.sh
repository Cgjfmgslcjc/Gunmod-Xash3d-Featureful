#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

fail() { echo "ERROR: $*" >&2; exit 1; }
check_repo() {
  local path="$1" expected="$2" label="$3"
  [[ -d "$path/.git" || -f "$path/.git" ]] || fail "$label submodule is not initialized: $path"
  local actual
  actual="$(git -C "$path" rev-parse HEAD)"
  [[ "$actual" == "$expected" ]] || fail "$label pin mismatch: expected $expected, got $actual"
  echo "OK: $label @ $actual"
}

check_repo upstream/xash3d-fwgs 3372becffbaa5ed0cf004c153a3b8f3eca9f3f42 "Xash3D FWGS"
check_repo upstream/halflife-featureful bd4ef3abccb37023c775439ba73fdcf44c5c1e66 "Featureful"
check_repo upstream/gunmod efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1 "Gunmod"

for path in \
  upstream/halflife-featureful/CMakeLists.txt \
  upstream/halflife-featureful/dlls/CMakeLists.txt \
  upstream/halflife-featureful/cl_dll/CMakeLists.txt \
  upstream/halflife-featureful/android/app/build.gradle \
  upstream/gunmod/dlls/gravgun.cpp \
  upstream/gunmod/dlls/coop.cpp \
  upstream/gunmod/dlls/enttools.cpp \
  upstream/gunmod/android/pak
do
  [[ -e "$path" ]] || fail "Required upstream input is missing: $path"
done

# Guard the adapted source interfaces and Android CMake integration.
grep -q 'TakeDamageResult CProp::TakeDamage' port/gunmod/prop.cpp || fail "CProp is missing the Featureful DamageInfo adapter"
grep -q 'KilledResult CProp::Killed' port/gunmod/prop.cpp || fail "CProp is missing the Featureful KilledResult adapter"
grep -q 'WeaponId() const override { return WEAPON_GRAVGUN; }' port/gunmod/gravgun.cpp || fail "Gravity gun is missing its Featureful weapon ID"
grep -q 'UseDecrement() override { return false; }' port/gunmod/gravgun.cpp || fail "Gravity gun must remain server-authoritative"
grep -q 'GUNMOD_PORT_ENABLE_GRAVGUN' patches/featureful/0001-enable-gunmod-prop.patch || fail "Android CMake integration patch is missing"

echo "Upstream and staged port source verification passed."
echo "This is a source-integrity check, not a game-DLL build or runtime test."
