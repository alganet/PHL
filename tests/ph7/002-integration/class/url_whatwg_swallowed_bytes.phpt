--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Uri\WhatWg\Url: the bytes an incomplete UTF-8 sequence swallows, per component
--FILE--
<?php
// php's lexbor gives a lead byte as many bytes as its high bits say, whatever
// they are. In the path a swallowed byte is always percent-encoded; in the
// query, the fragment and an opaque path it is no delimiter but is encoded by
// that component's own set; the authority swallows nothing at all.
foreach (["\xC3z", "\xE2\x82z", "\xE2z#", "\xF0z&b", "\xC3%", "\xC3/", "\xC3:", "\xC3 ?"] as $s) {
    foreach (['https://h.com/a' . $s . 'b', 'https://h.com/?q=' . $s . 'y', 'http://h.com/?' . $s . '&b',
              'https://h.com/#' . $s . 'f', 'foo:a' . $s . 'b?c', 'mailto:x' . $s . '#f'] as $u) {
        $url = Uri\WhatWg\Url::parse($u);
        echo bin2hex($s), ' ', $url ? $url->toAsciiString() . ' ' . json_encode([$url->getPath(), $url->getQuery(), $url->getFragment()]) : 'null', "\n";
    }
}
foreach (['https://u' . "\xC3@h.com/", 'https://u:p' . "\xC3@h/", 'https://u' . "\xE2z#v:p@h.com/", 'https://h' . "\xC3/x"] as $u) {
    $url = Uri\WhatWg\Url::parse($u);
    echo bin2hex($u), ' ', $url ? $url->toAsciiString() . ' ' . $url->getUsername() : 'null', "\n";
}
?>
--EXPECT--
c37a https://h.com/a%C3%7Ab ["\/a%C3%7Ab",null,null]
c37a https://h.com/?q=%C3zy ["\/","q=%C3zy",null]
c37a http://h.com/?%C3z&b ["\/","%C3z&b",null]
c37a https://h.com/#%C3zf ["\/",null,"%C3zf"]
c37a foo:a%C3zb?c ["a%C3zb","c",null]
c37a mailto:x%C3z#f ["x%C3z",null,"f"]
e2827a https://h.com/a%E2%82%7Ab ["\/a%E2%82%7Ab",null,null]
e2827a https://h.com/?q=%E2%82zy ["\/","q=%E2%82zy",null]
e2827a http://h.com/?%E2%82z&b ["\/","%E2%82z&b",null]
e2827a https://h.com/#%E2%82zf ["\/",null,"%E2%82zf"]
e2827a foo:a%E2%82zb?c ["a%E2%82zb","c",null]
e2827a mailto:x%E2%82z#f ["x%E2%82z",null,"f"]
e27a23 https://h.com/a%E2%7A%23b ["\/a%E2%7A%23b",null,null]
e27a23 https://h.com/?q=%E2z%23y ["\/","q=%E2z%23y",null]
e27a23 http://h.com/?%E2z%23&b ["\/","%E2z%23&b",null]
e27a23 https://h.com/#%E2z#f ["\/",null,"%E2z#f"]
e27a23 foo:a%E2z#b?c ["a%E2z#b","c",null]
e27a23 mailto:x%E2z##f ["x%E2z#",null,"f"]
f07a2662 https://h.com/a%F0%7A%26%62b ["\/a%F0%7A%26%62b",null,null]
f07a2662 https://h.com/?q=%F0z&by ["\/","q=%F0z&by",null]
f07a2662 http://h.com/?%F0z&b&b ["\/","%F0z&b&b",null]
f07a2662 https://h.com/#%F0z&bf ["\/",null,"%F0z&bf"]
f07a2662 foo:a%F0z&bb?c ["a%F0z&bb","c",null]
f07a2662 mailto:x%F0z&b#f ["x%F0z&b",null,"f"]
c325 https://h.com/a%C3%25b ["\/a%C3%25b",null,null]
c325 https://h.com/?q=%C3%y ["\/","q=%C3%y",null]
c325 http://h.com/?%C3%&b ["\/","%C3%&b",null]
c325 https://h.com/#%C3%f ["\/",null,"%C3%f"]
c325 foo:a%C3%b?c ["a%C3%b","c",null]
c325 mailto:x%C3%#f ["x%C3%",null,"f"]
c32f https://h.com/a%C3%2Fb ["\/a%C3%2Fb",null,null]
c32f https://h.com/?q=%C3/y ["\/","q=%C3\/y",null]
c32f http://h.com/?%C3/&b ["\/","%C3\/&b",null]
c32f https://h.com/#%C3/f ["\/",null,"%C3\/f"]
c32f foo:a%C3/b?c ["a%C3\/b","c",null]
c32f mailto:x%C3/#f ["x%C3\/",null,"f"]
c33a https://h.com/a%C3%3Ab ["\/a%C3%3Ab",null,null]
c33a https://h.com/?q=%C3:y ["\/","q=%C3:y",null]
c33a http://h.com/?%C3:&b ["\/","%C3:&b",null]
c33a https://h.com/#%C3:f ["\/",null,"%C3:f"]
c33a foo:a%C3:b?c ["a%C3:b","c",null]
c33a mailto:x%C3:#f ["x%C3:",null,"f"]
c3203f https://h.com/a%C3%20?b ["\/a%C3%20","b",null]
c3203f https://h.com/?q=%C3%20?y ["\/","q=%C3%20?y",null]
c3203f http://h.com/?%C3%20?&b ["\/","%C3%20?&b",null]
c3203f https://h.com/#%C3%20?f ["\/",null,"%C3%20?f"]
c3203f foo:a%C3%20?b?c ["a%C3%20","b?c",null]
c3203f mailto:x%C3%20?#f ["x%C3%20","","f"]
68747470733a2f2f75c340682e636f6d2f https://u%C3@h.com/ u%C3
68747470733a2f2f753a70c340682f https://u:p%C3@h/ u
68747470733a2f2f75e27a23763a7040682e636f6d2f null
68747470733a2f2f68c32f78 null
