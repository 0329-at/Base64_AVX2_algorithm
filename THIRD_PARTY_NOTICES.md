# Third-party notices

This project is distributed under the **MIT + No Capture License (MITNC-1.1)**,
SPDX identifier `LicenseRef-MITNC-1.1` (see `LICENSE`); it is a source-available
license, not an OSI-approved open-source license. The AVX2 algorithm and
lookup-table choices were informed by the following works; no third-party
source is vendored, but parts of the implementation are adapted from the ideas
and table layouts cited below. Third-party material identified in this file
remains available under its original license; preserve these notices when
redistributing the project or substantial portions of it.

## aklomp/base64

Project: https://github.com/aklomp/base64 (commit 096abd8 inspected for this refactor).

The encoder overlap-load reshuffle / translate structure and the decoder
refinements follow the AVX2 codec from aklomp/base64 (BSD-2-Clause):

```
Copyright (c) 2005-2007, Nick Galbreath
Copyright (c) 2015-2018, Wojciech Muła
Copyright (c) 2016-2017, Matthieu Darbois
Copyright (c) 2013-2022, Alfred Klomp
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

- Redistributions of source code must retain the above copyright notice,
  this list of conditions and the following disclaimer.
- Redistributions in binary form must reproduce the above copyright notice,
  this list of conditions and the following disclaimer in the documentation
  and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
```

## simdutf

Project: https://github.com/simdutf/simdutf (commit a4a471c, version 9.6.0, inspected for this refactor).

The decoder hash-LUT validation/translation scheme (originally by aqrit as used
by simdutf), the exact-tail 16+8+4 store pattern, the 12-byte encoder tail, and
parts of the 128-character block structure are adapted from simdutf (MIT):

```
Copyright 2021 The simdutf authors

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## Papers and other references

- Wojciech Muła and Daniel Lemire, "Faster Base64 Encoding and Decoding using
  AVX2 Instructions", ACM Transactions on the Web 12(3), 2018.
- Wojciech Muła and Daniel Lemire, "Base64 encoding and decoding at almost the
  speed of a memory copy", Software: Practice and Experience 50(2), 2020.
- Daniel Lemire, "Fast Forgiving Base64 Decoding with SIMD Instructions",
  ACM Transactions on Architecture and Code Optimization, 2026.

The cited papers and upstream projects remain under their respective licenses.
