# NeverExist / MaybeExist - cloud header transport

Build: `NeverExist-2.2091-native-5-cloud`
Target: the same hash-verified Geometry Dash executable as native-4-maybe.

This is the full native mod project, not a Geode mod and not a patch-only ZIP.
It retains the tri-state checkbox, same-atlas textures, ALL-empty negative rules,
MaybeExist matching, persistence, transformations and existing Browser previews.

## Install

1. Close Geometry Dash. Back up the working mod and a copy of the test level.
2. Extract ALL files/folders over `C:\Scripts\.cpp\NeverExist`.
3. Run `INSTALL_AND_BUILD.bat`. All six build/test stages must pass.
4. Use the existing game loader, or the existing UnrestrictedInputs `launch_both.bat`.
   No launcher rebuild, new atlas edit or PLIST patch is needed.

The DLL log is `GDST_Runtime.log`. Startup should show
`NeverExist-2.2091-native-5-cloud` and `[READY] 16 native hooks installed`.
The loader is intentionally not rebuilt by INSTALL_AND_BUILD. Keep its existing EXE.

## How it works

No manual header placement is needed. Save the level once with this mod installed.

* On full-level serialization, NeverExist/MaybeExist smart markers become ordinary
  Reference Only smart markers in the SAVED STRING, with two unused group IDs
  identifying their states. The existing square/slope object IDs are retained.
* One ordinary Geometry Dash text object at `(0,0)` contains the mapping and its
  CRC32 checksum. This is the starter code. It is a native level object, not a
  Windows overlay or a separate asset. Its readable text starts with NECLOUD1.
* Positions, rotations, flips, scales, and other object properties remain in the
  original objects. They are not encoded as a pile of displaced blocks.
* With the updated mod, opening the level in the EDITOR decodes the saved string
  BEFORE objects are constructed. The header and transport group tags are removed
  from that working copy, and the original NeverExist/MaybeExist states return.
* Without the mod, the ordinary Reference Only markers and small header remain.
  Vanilla does not gain NeverExist or MaybeExist matching semantics.
* Next save regenerates exactly one header from current live marker states. Deleting
  every special marker removes the need for a header. Existing local levels using
  native property157 values 2/3 still load; saving once converts their wire format.

The full-level serializer is used by normal save and autosave paths in the supplied
export. Uploading the newly saved level uses its serialized contents. No network
requests, uploads, or account modifications are made by this DLL.

## What is and is not covered

This preserves MARKERS STORED IN A LEVEL. It does not upload your separately stored
Smart Template Browser library, the mod itself, or your edited atlas files. A recipient
needs this updated mod and its normal texture setup for the custom editor behavior.
The pre-existing local template-matching implementation is unchanged.

Decoding runs on editor load. Gameplay loading is deliberately not hooked: these are
editor reference markers. In vanilla playback the carrier objects and header retain
normal game behavior. Delete/move/edit neither the header nor its reserved group tags
in a vanilla editor if you want the information to survive.

Cloud acceptance and actual upload/download preservation have NOT been tested on
Geometry Dash's servers. This is implemented transport, not a claim of verified
server compatibility. Live Windows/MSVC compilation and the two new hooks also need
an in-game test. Portable and native-string tests are in verification/REPORT.md.

## Safety / failure rules

* Only smart marker IDs 2895-2897 with an explicit, valid mapping are reconstructed.
  Unrelated blocks or text at the origin are not deleted or converted.
* The encoder reserves two native group IDs from 1-9999 not appearing as integer
  tokens anywhere in the level, including trigger targets and group memberships.
  It adds one tag per special marker, keeping existing memberships.
* No free pair, a marker already using ten groups (this transport's conservative limit), malformed relevant properties,
  or an oversized (>64 MiB) level prevents transport rather than dropping data.
  The original local serialization is preserved. A rejection is NOT cloud-ready;
  a dialog/log explains it. Do not upload assuming it was encoded after a rejection.
* A bad CRC, moved header, unknown version, conflicting headers, or contradictory
  tags prevents decoding; original ordinary objects are left intact. A warning is
  logged/shown. There is no arbitrary code/data-pointer execution from the header.
* Equivalent duplicate headers are removed during decoding. Unrelated objects
  remain. CRC32 detects accidental header edits, not malicious tampering.
* Reordering properties/objects/groups, moving a carrier, or deleting individual
  carriers in vanilla is supported. Combining independently encoded whole levels
  with conflicting mappings is deliberately rejected instead of guessing.

## First test

Use a COPY of a small level with one NeverExist, one MaybeExist and an ordinary
Reference Only marker. Give them different positions, rotations and optional groups.

1. Save with this version. Look for `[CLOUD ENCODE] Never=1 Maybe=1 headers=1 ...`.
2. Leave/reopen the editor. Look for `[CLOUD DECODE] Never=1 Maybe=1 ...`.
   The red/orange appearances, states, positions and existing group memberships
   should match. The starter header should not appear in the modded editor.
3. Save/reopen again: no duplicate objects or extra headers should accumulate.
4. Only then upload a test copy. Download a fresh copy through the actual game and
   open its editor with this mod. Confirm `[CLOUD DECODE]` and both marker states.
5. To test the vanilla fallback, close the game, launch WITHOUT either mod, and open
   a separate copy. Expect ordinary Reference Only markers plus a small NECLOUD1
   text object at the origin. Do not remove that text or carrier tags.

The last two checks require the user's actual game/server; no fake success log is
included. Keep the original working level until that round trip is verified.
