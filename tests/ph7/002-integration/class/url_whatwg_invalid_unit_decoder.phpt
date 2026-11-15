--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\WhatWg\Url: InvalidUrlUnit judged by lexbor's own UTF-8 decoder, and its trim
--FILE--
<?php
// lexbor's decoder clears only the top bit of a following byte, so `\xC0D` is
// `D` (no error) and `\xC0\x00`/`\xE0\x80\x80` are NUL (one); U+0080..U+009F are
// no URL code points; a sequence that decodes to `%` is an error in the path
// and, elsewhere, unless two hex digits follow. The fresh-parse trim runs the
// same decoder from both ends; a setter's value is never trimmed.
function show($u) {
    $e = [];
    $url = Uri\WhatWg\Url::parse($u, null, $e);
    echo bin2hex($u), ' ', $url ? $url->toAsciiString() : 'null', ' ',
        implode(',', array_map(fn($x) => $x->type->name . '@' . bin2hex($x->context), $e)), "\n";
}
foreach (["\xC0D", "\xC0\x00", "\xC0\xCC", "\xC0\xFF", "\xE0\x80\x80", "\xC2\x88", "\xC2\x17", "\xC2\xA0",
          "\xC0\x25", "\xC0\x2541", "\xC0\xA5zz"] as $s) {
    show('https://h.com/a' . $s . 'b');
    show('https://h.com/?' . $s . 'z');
    show('https://h.com/#' . $s);
}
foreach (["\x80https://h.com/p", "\xC0\xA0https://h.com/p", "https://h.com/p\xC0\xA0", "https://h.com/p\xE0\x00\x94",
          "https://h.com/p\x80\x80\x80\x80\x80", "\xC3https://h.com/p", "https://h.com/p\xC3"] as $u) {
    show($u);
}
$base = Uri\WhatWg\Url::parse('https://h.com/p?q#f');
echo $base->withPath("/a\xC3")->toAsciiString(), ' ', $base->withQuery("q\xE2\x82")->toAsciiString(), ' ',
    $base->withFragment("f\xC3")->toAsciiString(), "\n";
?>
--EXPECT--
68747470733a2f2f682e636f6d2f61c04462 https://h.com/a%C0%44b 
68747470733a2f2f682e636f6d2f3fc0447a https://h.com/?%C0Dz 
68747470733a2f2f682e636f6d2f23c044 https://h.com/#%C0D 
68747470733a2f2f682e636f6d2f61c00062 https://h.com/a%C0%00b InvalidUrlUnit@c0
68747470733a2f2f682e636f6d2f3fc0007a https://h.com/?%C0%00z InvalidUrlUnit@c0
68747470733a2f2f682e636f6d2f23c000 https://h.com/# InvalidUrlUnit@c0
68747470733a2f2f682e636f6d2f61c0cc62 https://h.com/a%C0%CCb 
68747470733a2f2f682e636f6d2f3fc0cc7a https://h.com/?%C0%CCz 
68747470733a2f2f682e636f6d2f23c0cc https://h.com/# InvalidUrlUnit@c0cc
68747470733a2f2f682e636f6d2f61c0ff62 https://h.com/a%C0%FFb InvalidUrlUnit@c0ff62
68747470733a2f2f682e636f6d2f3fc0ff7a https://h.com/?%C0%FFz InvalidUrlUnit@c0ff7a
68747470733a2f2f682e636f6d2f23c0ff https://h.com/#%C0%FF InvalidUrlUnit@c0ff
68747470733a2f2f682e636f6d2f61e0808062 https://h.com/a%E0%80%80b InvalidUrlUnit@e0808062
68747470733a2f2f682e636f6d2f3fe080807a https://h.com/?%E0%80%80z InvalidUrlUnit@e080807a
68747470733a2f2f682e636f6d2f23e08080 https://h.com/# InvalidUrlUnit@e08080
68747470733a2f2f682e636f6d2f61c28862 https://h.com/a%C2%88b InvalidUrlUnit@c28862
68747470733a2f2f682e636f6d2f3fc2887a https://h.com/?%C2%88z InvalidUrlUnit@c2887a
68747470733a2f2f682e636f6d2f23c288 https://h.com/#%C2%88 InvalidUrlUnit@c288
68747470733a2f2f682e636f6d2f61c21762 https://h.com/a%C2%17b InvalidUrlUnit@c21762
68747470733a2f2f682e636f6d2f3fc2177a https://h.com/?%C2%17z InvalidUrlUnit@c2177a
68747470733a2f2f682e636f6d2f23c217 https://h.com/# InvalidUrlUnit@c217
68747470733a2f2f682e636f6d2f61c2a062 https://h.com/a%C2%A0b 
68747470733a2f2f682e636f6d2f3fc2a07a https://h.com/?%C2%A0z 
68747470733a2f2f682e636f6d2f23c2a0 https://h.com/#%C2%A0 
68747470733a2f2f682e636f6d2f61c02562 https://h.com/a%C0%25b InvalidUrlUnit@c02562
68747470733a2f2f682e636f6d2f3fc0257a https://h.com/?%C0%z InvalidUrlUnit@c0257a
68747470733a2f2f682e636f6d2f23c025 https://h.com/#%C0% InvalidUrlUnit@c025
68747470733a2f2f682e636f6d2f61c025343162 https://h.com/a%C0%2541b InvalidUrlUnit@c025343162
68747470733a2f2f682e636f6d2f3fc02534317a https://h.com/?%C0%41z 
68747470733a2f2f682e636f6d2f23c0253431 https://h.com/#%C0%41 
68747470733a2f2f682e636f6d2f61c0a57a7a62 https://h.com/a%C0%A5zzb InvalidUrlUnit@c0a57a7a62
68747470733a2f2f682e636f6d2f3fc0a57a7a7a https://h.com/?%C0%A5zzz InvalidUrlUnit@c0a57a7a7a
68747470733a2f2f682e636f6d2f23c0a57a7a https://h.com/#%C0%A5zz InvalidUrlUnit@c0a57a7a
8068747470733a2f2f682e636f6d2f70 https://h.com/p InvalidUrlUnit@8068747470733a2f2f682e636f6d2f70
c0a068747470733a2f2f682e636f6d2f70 null MissingSchemeNonRelativeUrl@c0a068747470733a2f2f682e636f6d2f70
68747470733a2f2f682e636f6d2f70c0a0 https://h.com/p InvalidUrlUnit@c0a0
68747470733a2f2f682e636f6d2f70e00094 https://h.com/p InvalidUrlUnit@e0
68747470733a2f2f682e636f6d2f708080808080 https://h.com/p%80 InvalidUrlUnit@8080808080,InvalidUrlUnit@80808080
c368747470733a2f2f682e636f6d2f70 null MissingSchemeNonRelativeUrl@c368747470733a2f2f682e636f6d2f70
68747470733a2f2f682e636f6d2f70c3 https://h.com/p InvalidUrlUnit@c3
https://h.com/a%C3?q#f https://h.com/p?q%E2%82#f https://h.com/p?q#f%C3
