# comiczip
This filter opens comic books in ZIP and TAR archives and outputs a page, the first by default, as it is stored, for the decoder of its picture format (JPEG, PNG, WebP, GIF...).

## What it does, and what it leaves to other filters

The filter lists the pictures of the archive in the order of their names -
numbers compared as numbers, so that `page9` comes before `page10`, hidden files
and `__MACOSX` left out - extracts one, and hands it over unchanged. It decodes no
picture: a page names the decoders its pictures need, or leaves `with` out and
the registry gives them.

```html
<img is="universal-img_1" src="book.cbz" using="mm_solver_minimal_1.0.9"
     with="comiczip_1;libjpeg_1;libpng_1;libwebp_1">
```

The format of a picture is read from its first bytes, not from its name: JPEG,
PNG, WebP, GIF, TIFF, JPEG 2000, BMP, AVIF, HEIF, JPEG XL, JPEG XR and QOI are
recognised. The first six were tried with their decoders.

There is one filter for each kind of archive:

| Files | Archive | Filter |
|---|---|---|
| `.cbz`, `.cbt` | ZIP, TAR | [comiczip](https://github.com/Bevara/comiczip) |
| `.cbr` | RAR | [libarchive](https://github.com/Bevara/libarchive) |
| `.cb7` | 7z | [comic7z](https://github.com/Bevara/comic7z) |

Archives often go by the name of another kind. The first bytes tell, and the file
then goes on, untouched, to the filter that reads it, if the page has it.

`cb_zip.c` reads both kinds of archive, without a library: stored and deflated
files, ZIP64, and in TAR the long names of GNU and POSIX. The decompression is
the zlib that the solver already has. A ZIP archive cut short, that lost its list of
files, is read from the headers in front of each file.

## Limits

- Files protected by a password are refused, and so are other compressions than
  deflate, which readers of comic books do not write.
- A page that fails its checksum is refused.

## Choosing a page

The number of pages goes to the page in the member `contents` of the JSON text set
as `Metadata` (`meta_json.h`): `contents()` of the universal tags returns it as a
list, and `item="3"` or `select(3)` chooses. Pages are counted from 1. It takes the
full solver 1.0.14 and the universal tags 1.0.13, or later ones.

## Verification

| Checked | Against | Result |
|---|---|---|
| the first page of 4 comic books | Python's zipfile | identical, byte for byte |
| TAR archives with long names, GNU and POSIX | the files archived | identical |
| 240,000 damaged archives, natively | AddressSanitizer, UndefinedBehaviorSanitizer | no fault |

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute comiczip_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
