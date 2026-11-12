--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_strcut() under UTF-7 and UTF7-IMAP cuts bytes and writes what they hold
--DESCRIPTION--
php reads the bytes before $start (so a cut that starts inside a base64 run
reads on in it), then grows the range one byte at a time while what it decodes
to, written out again and closed, fits $length: the answer is a re-encoding,
never longer than $length, and a run the range cuts into contributes nothing
of the character it had not finished. A trial close also counts the error a
cut-short IMAP run would report, which stops some ranges a byte early. Here
the string was decoded to characters and cut by character offsets, so answers
ran past $length.
--FILE--
<?php
$s = mb_convert_encoding("Hi £€ 日本 ok", "UTF-7", "UTF-8");
echo $s, "\n";
foreach ([[0,3],[1,4],[2,5],[3,6],[4,8],[5,3],[6,7],[0,100],[8,2],[10,5],[-6,4],[3,-4]] as [$a,$l]) {
    echo "$a,$l: [", mb_strcut($s, $a, $l, "UTF-7"), "]\n";
}
$i = mb_convert_encoding("日本語テキスト", "UTF7-IMAP", "UTF-8");
echo $i, "\n";
foreach ([[0,4],[1,5],[3,6],[2,9],[0,null]] as [$a,$l]) {
    echo "imap $a,", var_export($l, true), ": [", mb_strcut($i, $a, $l, "UTF7-IMAP"), "]\n";
}
// malformed input: a run cut short, a stray shift
foreach (["+AKMg-", "+AKM", "a+", "x+-y"] as $r) {
    echo "$r: [", mb_strcut($r, 0, 5, "UTF-7"), "] [", mb_strcut($r, 1, 4, "UTF-7"), "]\n";
}
--EXPECT--
Hi +AKMgrA +ZeVnLA ok
0,3: [Hi ]
1,4: [i ]
2,5: [ ]
3,6: [+AKM-]
4,8: [+AKMgrA ]
5,3: []
6,7: [+AKM-]
0,100: [Hi +AKMgrA +ZeVnLA ok]
8,2: []
10,5: [ ]
-6,4: []
3,-4: [+AKMgrA +ZeU-]
&ZeVnLIqeMMYwrTC5MMg-
imap 0,4: []
imap 1,5: []
imap 3,6: [&ZeU-]
imap 2,9: [&ZeVnLA-]
imap 0,NULL: [&ZeVnLIqeMMYwrTC5-]
+AKMg-: [+AKM?] []
+AKM: [] []
a+: [a] []
x+-y: [x] []
