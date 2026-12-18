# Third party notices

## cherryrgb-rs (model list)

The list of Cherry keyboard models in `core/Models.cpp` (USB product ids, names, which boards have been tested, the
alternate service-mode ids) is derived from `docs/COMPATIBILITY.md` of cherryrgb-rs,
https://github.com/skraus-dev/cherryrgb-rs, which is MIT licensed:

```
MIT License

Copyright (c) 2023 Sebastian Kraus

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
```

The protocol layouts used by this project were also first documented by that project and by the vendor tool traffic it
recorded; the vendor packets in `tests/tst_protocol.cpp` come from its unit tests.
