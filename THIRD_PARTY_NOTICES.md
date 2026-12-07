# Third-party notices

DropPoint ships the following third-party components.

## Cisco openh264 — BSD 2-Clause License

Used in builds with `DROPPOINT_SIGHT_VIDEO` to encode the H.264 sight
stream. Copyright (c) 2013-2016 Cisco Systems, Inc. and other contributors.

> Copyright (c) 2013, Cisco Systems
> All rights reserved.
>
> Redistribution and use in source and binary forms, with or without modification,
> are permitted provided that the following conditions are met:
>
> * Redistributions of source code must retain the above copyright notice, this
>   list of conditions and the following disclaimer.
>
> * Redistributions in binary form must reproduce the above copyright notice, this
>   list of conditions and the following disclaimer in the documentation and/or
>   other materials provided with the distribution.
>
> THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
> ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
> WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
> DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
> ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
> (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
> LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
> ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
> (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
> SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

(openh264 is fetched at build time from
https://github.com/cisco/openh264 — no Cisco binaries are distributed.)

## monocypher — CC0-1.0 / BSD-2-Clause (dual licensed)

Vendored at `third_party/monocypher`. Ed25519 signatures for DropPoint's
license files. Written by Loup Vaillant (loup@loup-vaillant.fr).

Monocypher is dual-licensed under the BSD-2-Clause licence and the Creative
Commons CC0-1.0 public-domain dedication; the project uses it under CC0.
See `third_party/monocypher/monocypher.h` for the full terms.

## font8x8 — public domain

The 8x8 bitmap font embedded in `src/sight/font8x8.h` is `font8x8_basic` by
Daniel Hepper (https://github.com/dhepper/font8x8), released into the public
domain; it is based on the public-domain IBM VGA font collection assembled
by Marcel Sondaar.

## yaml-cpp — MIT License

Fetched at build time (https://github.com/jbeder/yaml-cpp, tag 0.8.0) for
configuration-file parsing.

> Copyright (c) 2008-2015 Jesse Beder.
>
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
> SOFTWARE.
