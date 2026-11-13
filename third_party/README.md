# third_party

Libraries kept in the repository, because they are changed for the engine
or are not packaged anywhere we can fetch them from. Most libraries are not
here: the build fetches them at a fixed version (see
[docs/DEPENDENCIES.md](../docs/DEPENDENCIES.md), the full list with every
version and licence).

Each folder is one library, with its own licence file and a
`KKE_VENDORED.md` that says where it came from, which version, and what we
changed (FEMFX, our fork, has `KKE_FORK.md`; SPIRV-Cross has `README.kke`;
Tracy is described in its row of docs/DEPENDENCIES.md).

`LICENSES/` holds the licences of code we learned from and adapted into the
engine's own files (each file names the engine files it covers). Every
download ships all of them in `THIRD_PARTY_LICENSES.txt`.

The whole map: [docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md).
