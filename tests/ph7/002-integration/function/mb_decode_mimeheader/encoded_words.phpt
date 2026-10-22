--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_decode_mimeheader(): RFC 2047 encoded words (B and Q, any case) decoded into the internal encoding, whitespace between two words dropped and after one kept as a space, folded lines joined except at the very end, and malformed or unknown-charset words left as text -- errors are a plain "?" that mb_substitute_character() and the illegal_chars counter never see
--FILE--
<?php
$cases = [
    'Subject: =?UTF-8?B?w6l0w6k=?=',
    '=?UTF-8?Q?caf=C3=A9_au_lait?=',
    '=?utf-8?q?caf=c3=a9?=',
    '=?ISO-8859-1?Q?caf=E9?= =?ISO-8859-1?Q?_cr=E8me?=',
    "=?UTF-8?B?w6k=?=\r\n =?UTF-8?B?w6k=?=",
    "=?UTF-8?B?w6k=?= plain",
    "=?UTF-8?B?w6k=?=  \t =?UTF-8?B?w6k=?= x",
    "folded\r\n  line\r\n",
    "a\nb\r\n\r\nc",
    "trailing\r\n   ",
    '=?UTF-8?X?abc?=',
    '=?NOPE?B?w6k=?=',
    '=?UTF-8?B?w6k',
    '=?UTF-8?B?w6k?',
    '=?UTF-8?B?w6!k=?=',
    '=?UTF-8?Q?a=ZZb=4?=',
    "=?UTF-8?Q?soft=\r\nbreak?=",
    "=?UTF-8?Q?soft=\nbreak?=",
    '=?UTF-8?B?w6l0?=suffix',
    '=?UTF-8??w6k=?=',
    '=?',
    '=?a?',
    '==?UTF-8?B?w6k=?=',
    "caf\xc3\xa9 raw",
    '=?UTF-8?B?/w==?=',
    '=?ISO-8859-1?B?6Q==?=',
    '=?UCS-2?B?AOk=?=',
    '=?UCS-2?B?//4AAOk=?=',
    '=?windows-1252?Q?=80=9F?=',
    '=?US-ASCII?Q?=E9?=',
    '=?latin1?Q?=E9?=',
    '',
    '=?UTF-8?B?w6k=?==?UTF-8?B?w6k=?=',
    "x\r",
];
foreach (['UTF-8', 'ISO-8859-1', 'ASCII', 'UCS-2LE'] as $int) {
    mb_internal_encoding($int);
    echo "== $int\n";
    foreach ($cases as $c) {
        echo json_encode($c), ' => ', bin2hex(mb_decode_mimeheader($c)), "\n";
    }
}
mb_internal_encoding('UTF-8');
mb_substitute_character(0x2A);
echo bin2hex(mb_decode_mimeheader('=?UTF-8?B?/w==?= x' . "\xff")), ' ', mb_get_info('illegal_chars'), "\n";
--EXPECT--
== UTF-8
"Subject: =?UTF-8?B?w6l0w6k=?=" => 5375626a6563743a20c3a974c3a9
"=?UTF-8?Q?caf=C3=A9_au_lait?=" => 636166c3a9206175206c616974
"=?utf-8?q?caf=c3=a9?=" => 636166c3a9
"=?ISO-8859-1?Q?caf=E9?= =?ISO-8859-1?Q?_cr=E8me?=" => 636166c3a9206372c3a86d65
"=?UTF-8?B?w6k=?=\r\n =?UTF-8?B?w6k=?=" => c3a9c3a9
"=?UTF-8?B?w6k=?= plain" => c3a920706c61696e
"=?UTF-8?B?w6k=?=  \t =?UTF-8?B?w6k=?= x" => c3a9c3a92078
"folded\r\n  line\r\n" => 666f6c646564206c696e65
"a\nb\r\n\r\nc" => 6120622063
"trailing\r\n   " => 747261696c696e67
"=?UTF-8?X?abc?=" => 3d3f5554462d383f583f6162633f3d
"=?NOPE?B?w6k=?=" => 3d3f4e4f50453f423f77366b3d3f3d
"=?UTF-8?B?w6k" => c3a9
"=?UTF-8?B?w6k?" => c3a9
"=?UTF-8?B?w6!k=?=" => 3fc3a9
"=?UTF-8?Q?a=ZZb=4?=" => 613d623d34
"=?UTF-8?Q?soft=\r\nbreak?=" => 736f6674627265616b
"=?UTF-8?Q?soft=\nbreak?=" => 736f6674627265616b
"=?UTF-8?B?w6l0?=suffix" => c3a974737566666978
"=?UTF-8??w6k=?=" => 3d3f5554462d383f3f77366b3d3f3d
"=?" => 3d3f
"=?a?" => 3d3f613f
"==?UTF-8?B?w6k=?=" => 3dc3a9
"caf\u00e9 raw" => 6361663f3f20726177
"=?UTF-8?B?\/w==?=" => 3f
"=?ISO-8859-1?B?6Q==?=" => c3a9
"=?UCS-2?B?AOk=?=" => c3a9
"=?UCS-2?B?\/\/4AAOk=?=" => 003f
"=?windows-1252?Q?=80=9F?=" => e282acc5b8
"=?US-ASCII?Q?=E9?=" => 3f
"=?latin1?Q?=E9?=" => c3a9
"" => 
"=?UTF-8?B?w6k=?==?UTF-8?B?w6k=?=" => c3a9c3a9
"x\r" => 78
== ISO-8859-1
"Subject: =?UTF-8?B?w6l0w6k=?=" => 5375626a6563743a20e974e9
"=?UTF-8?Q?caf=C3=A9_au_lait?=" => 636166e9206175206c616974
"=?utf-8?q?caf=c3=a9?=" => 636166e9
"=?ISO-8859-1?Q?caf=E9?= =?ISO-8859-1?Q?_cr=E8me?=" => 636166e9206372e86d65
"=?UTF-8?B?w6k=?=\r\n =?UTF-8?B?w6k=?=" => e9e9
"=?UTF-8?B?w6k=?= plain" => e920706c61696e
"=?UTF-8?B?w6k=?=  \t =?UTF-8?B?w6k=?= x" => e9e92078
"folded\r\n  line\r\n" => 666f6c646564206c696e65
"a\nb\r\n\r\nc" => 6120622063
"trailing\r\n   " => 747261696c696e67
"=?UTF-8?X?abc?=" => 3d3f5554462d383f583f6162633f3d
"=?NOPE?B?w6k=?=" => 3d3f4e4f50453f423f77366b3d3f3d
"=?UTF-8?B?w6k" => e9
"=?UTF-8?B?w6k?" => e9
"=?UTF-8?B?w6!k=?=" => 3fe9
"=?UTF-8?Q?a=ZZb=4?=" => 613d623d34
"=?UTF-8?Q?soft=\r\nbreak?=" => 736f6674627265616b
"=?UTF-8?Q?soft=\nbreak?=" => 736f6674627265616b
"=?UTF-8?B?w6l0?=suffix" => e974737566666978
"=?UTF-8??w6k=?=" => 3d3f5554462d383f3f77366b3d3f3d
"=?" => 3d3f
"=?a?" => 3d3f613f
"==?UTF-8?B?w6k=?=" => 3de9
"caf\u00e9 raw" => 6361663f3f20726177
"=?UTF-8?B?\/w==?=" => 3f
"=?ISO-8859-1?B?6Q==?=" => e9
"=?UCS-2?B?AOk=?=" => e9
"=?UCS-2?B?\/\/4AAOk=?=" => 003f
"=?windows-1252?Q?=80=9F?=" => 3f3f
"=?US-ASCII?Q?=E9?=" => 3f
"=?latin1?Q?=E9?=" => e9
"" => 
"=?UTF-8?B?w6k=?==?UTF-8?B?w6k=?=" => e9e9
"x\r" => 78
== ASCII
"Subject: =?UTF-8?B?w6l0w6k=?=" => 5375626a6563743a203f743f
"=?UTF-8?Q?caf=C3=A9_au_lait?=" => 6361663f206175206c616974
"=?utf-8?q?caf=c3=a9?=" => 6361663f
"=?ISO-8859-1?Q?caf=E9?= =?ISO-8859-1?Q?_cr=E8me?=" => 6361663f2063723f6d65
"=?UTF-8?B?w6k=?=\r\n =?UTF-8?B?w6k=?=" => 3f3f
"=?UTF-8?B?w6k=?= plain" => 3f20706c61696e
"=?UTF-8?B?w6k=?=  \t =?UTF-8?B?w6k=?= x" => 3f3f2078
"folded\r\n  line\r\n" => 666f6c646564206c696e65
"a\nb\r\n\r\nc" => 6120622063
"trailing\r\n   " => 747261696c696e67
"=?UTF-8?X?abc?=" => 3d3f5554462d383f583f6162633f3d
"=?NOPE?B?w6k=?=" => 3d3f4e4f50453f423f77366b3d3f3d
"=?UTF-8?B?w6k" => 3f
"=?UTF-8?B?w6k?" => 3f
"=?UTF-8?B?w6!k=?=" => 3f3f
"=?UTF-8?Q?a=ZZb=4?=" => 613d623d34
"=?UTF-8?Q?soft=\r\nbreak?=" => 736f6674627265616b
"=?UTF-8?Q?soft=\nbreak?=" => 736f6674627265616b
"=?UTF-8?B?w6l0?=suffix" => 3f74737566666978
"=?UTF-8??w6k=?=" => 3d3f5554462d383f3f77366b3d3f3d
"=?" => 3d3f
"=?a?" => 3d3f613f
"==?UTF-8?B?w6k=?=" => 3d3f
"caf\u00e9 raw" => 6361663f3f20726177
"=?UTF-8?B?\/w==?=" => 3f
"=?ISO-8859-1?B?6Q==?=" => 3f
"=?UCS-2?B?AOk=?=" => 3f
"=?UCS-2?B?\/\/4AAOk=?=" => 003f
"=?windows-1252?Q?=80=9F?=" => 3f3f
"=?US-ASCII?Q?=E9?=" => 3f
"=?latin1?Q?=E9?=" => 3f
"" => 
"=?UTF-8?B?w6k=?==?UTF-8?B?w6k=?=" => 3f3f
"x\r" => 78
== UCS-2LE
"Subject: =?UTF-8?B?w6l0w6k=?=" => 5300750062006a006500630074003a002000e9007400e900
"=?UTF-8?Q?caf=C3=A9_au_lait?=" => 630061006600e90020006100750020006c00610069007400
"=?utf-8?q?caf=c3=a9?=" => 630061006600e900
"=?ISO-8859-1?Q?caf=E9?= =?ISO-8859-1?Q?_cr=E8me?=" => 630061006600e900200063007200e8006d006500
"=?UTF-8?B?w6k=?=\r\n =?UTF-8?B?w6k=?=" => e900e900
"=?UTF-8?B?w6k=?= plain" => e900200070006c00610069006e00
"=?UTF-8?B?w6k=?=  \t =?UTF-8?B?w6k=?= x" => e900e90020007800
"folded\r\n  line\r\n" => 66006f006c0064006500640020006c0069006e006500
"a\nb\r\n\r\nc" => 61002000620020006300
"trailing\r\n   " => 74007200610069006c0069006e006700
"=?UTF-8?X?abc?=" => 3d003f005500540046002d0038003f0058003f006100620063003f003d00
"=?NOPE?B?w6k=?=" => 3d003f004e004f00500045003f0042003f00770036006b003d003f003d00
"=?UTF-8?B?w6k" => e900
"=?UTF-8?B?w6k?" => e900
"=?UTF-8?B?w6!k=?=" => 3f00e900
"=?UTF-8?Q?a=ZZb=4?=" => 61003d0062003d003400
"=?UTF-8?Q?soft=\r\nbreak?=" => 73006f006600740062007200650061006b00
"=?UTF-8?Q?soft=\nbreak?=" => 73006f006600740062007200650061006b00
"=?UTF-8?B?w6l0?=suffix" => e9007400730075006600660069007800
"=?UTF-8??w6k=?=" => 3d003f005500540046002d0038003f003f00770036006b003d003f003d00
"=?" => 3d003f00
"=?a?" => 3d003f0061003f00
"==?UTF-8?B?w6k=?=" => 3d00e900
"caf\u00e9 raw" => 6300610066003f003f002000720061007700
"=?UTF-8?B?\/w==?=" => 3f00
"=?ISO-8859-1?B?6Q==?=" => e900
"=?UCS-2?B?AOk=?=" => e900
"=?UCS-2?B?\/\/4AAOk=?=" => 00003f00
"=?windows-1252?Q?=80=9F?=" => ac207801
"=?US-ASCII?Q?=E9?=" => 3f00
"=?latin1?Q?=E9?=" => e900
"" => 
"=?UTF-8?B?w6k=?==?UTF-8?B?w6k=?=" => e900e900
"x\r" => 7800
3f20783f 0
