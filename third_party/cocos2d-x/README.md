# Vendored cocos2d-x subset

Only the headers/sources required to build `csd2csb_lib` are vendored here, so the
project builds without a local cocos2d-x checkout:

| Path | Origin | License |
| --- | --- | --- |
| `cocos/editor-support/cocostudio/CSParseBinary_generated.h` | cocos2d-x 3.x, generated FlatBuffers schema | MIT (`LICENSE`) |
| `external/flatbuffers/flatbuffers.h`, `util.h` | bundled FlatBuffers (header-only, C++11) | Apache-2.0 (`external/flatbuffers/LICENSE.txt`) |
| `external/tinyxml2/tinyxml2.{h,cpp}` | tinyxml2 3.x | zlib (`external/tinyxml2/LICENSE.txt`) |

These files are unmodified copies kept byte-identical to the upstream engine headers.
To build against a full engine checkout instead, configure with
`-DCOCOS2DX_ROOT=<path/to/cocos2d-x>` or set the `COCOS2DX_ROOT` environment variable.
