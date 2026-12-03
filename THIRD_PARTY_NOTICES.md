# Third-party notices

## JUCE and bundled components

SpaceIt builds with JUCE 9.0.6 at commit `654bdbc7a9db0dae90849b44abe91f339e9f0768` under the AGPLv3 option. JUCE ships its license and component notices with the pinned source. [JUCE license](https://github.com/juce-framework/JUCE/blob/654bdbc7a9db0dae90849b44abe91f339e9f0768/LICENSE.md) · [JUCE SPDX inventory](https://github.com/juce-framework/JUCE/blob/654bdbc7a9db0dae90849b44abe91f339e9f0768/JUCE.spdx.json)

| Component supplied by JUCE | Version | License |
| --- | --- | --- |
| VST3 SDK | 3.8.0 | MIT, transcribed below |
| AudioUnitSDK (macOS AU) | 1.1.0 | Apache-2.0 |
| libwebp | 1.6.0 | BSD-3-Clause, transcribed below |
| HarfBuzz | 15.0.0 | MIT-Modern-Variant |
| SheenBidi | 2.9.0 | Apache-2.0 |
| LunaSVG and PlutoVG | 3.5.0 and 1.3.2 | MIT |
| libpng | 1.6.58 | libpng-2.0 |
| jpeglib | 10.0 | IJG |
| zlib | 1.3.2 | Zlib |
| FLAC, libogg and libvorbis | 1.5.0, 1.3.6 and 1.3.7 | BSD-3-Clause |
| Opus, opusfile and libopusenc | 1.6.1, 0.12-59-g6dfd29e and 0.3 | BSD-3-Clause |

Linux builds use system ALSA, JACK, FreeType, Fontconfig and X11 dependencies. The host distributions provide their notices.

## Fonts and artwork

- Cormorant Garamond Light, Copyright 2015 the Cormorant Project Authors (github.com/CatharsisFonts/Cormorant). Revision `016784836d2ad47bc4c62b7f504a0a5875d85aeb`. [Full SIL Open Font License 1.1](ui/assets/fonts/OFL.txt)
- Pinyon Script Regular 1.008, Copyright 2024 The Pinyon Project Authors (https://github.com/SorkinType/Pinyon). Google Fonts revision `97cf8d1a2adfe769ebf8690d181ff949657a570f`. [Full SIL Open Font License 1.1](ui/assets/fonts/PinyonScript-OFL.txt)

The faceplate visuals were created with an image model and processed with the project's asset tools. The final files, transformations and source identifiers are recorded in the [runtime asset manifest](ui/assets/webp/manifest.json).

## Validation tool

GitHub Actions runs Tracktion pluginval 1.0.4 as a separate validator. SpaceIt links only the components required to build the application and plug-in. [pluginval 1.0.4](https://github.com/Tracktion/pluginval/releases/tag/v1.0.4)

## VST3 SDK notice

VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries.

The SDK usage guidelines give the attribution “VST is a registered trademark of Steinberg Media Technologies GmbH.”

~~~text
//-----------------------------------------------------------------------------
MIT License

Copyright (c) 2025, Steinberg Media Technologies GmbH

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

//---------------------------------------------------------------------------------
~~~

## libwebp notice

~~~text
Copyright (c) 2010, Google Inc. All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

  * Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.

  * Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in
    the documentation and/or other materials provided with the
    distribution.

  * Neither the name of Google nor the names of its contributors may
    be used to endorse or promote products derived from this software
    without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
~~~
