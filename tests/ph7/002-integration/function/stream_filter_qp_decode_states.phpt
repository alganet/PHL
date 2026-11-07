--TEST--
convert.quoted-printable-decode keeps php's decoder states across writes and refusals
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
function qp(array $chunks, ?string $lb = null) {
    $s = fopen('php://memory', 'wb+');
    $f = stream_filter_append($s, 'convert.quoted-printable-decode', STREAM_FILTER_WRITE,
        $lb === null ? [] : ['line-break-chars' => $lb]);
    $answers = [];
    foreach ($chunks as $c) {
        $answers[] = var_export(fwrite($s, $c), true);
    }
    $answers[] = 'remove ' . var_export(stream_filter_remove($f), true);
    rewind($s);
    echo implode(', ', $answers), ' => ', json_encode(stream_get_contents($s)), "\n";
}
echo "-- soft breaks are auto-detected\n";
qp(["a=\r\nb=\nc=\rd"]);
echo "-- transport padding before the break\n";
qp(["a= \t\r\nb"]);
qp(["a= x"]);
echo "-- an escape split across writes\n";
qp(["=4", "1=", "4", "2"]);
echo "-- a refusal keeps the decoder where the bad byte found it\n";
qp([" -=()\r\n", " -=\r\n", "\r\n"], "\r\n");
qp(["=Z", "41"]);
echo "-- a named break\n";
qp(["a=XYb=Xc"], "XY");
qp(["a=\r\nb"], "XY");
qp(["a=\nb"], "\n");
--EXPECTF--
-- soft breaks are auto-detected
11, remove true => "abcd"
-- transport padding before the break

Warning: fwrite(): Stream filter (convert.quoted-printable-decode): invalid byte sequence in %s on line 8
false, remove true => ""

Warning: fwrite(): Stream filter (convert.quoted-printable-decode): invalid byte sequence in %s on line 8
false, remove true => ""
-- an escape split across writes
2, 2, 1, 1, remove true => "AB"
-- a refusal keeps the decoder where the bad byte found it

Warning: fwrite(): Stream filter (convert.quoted-printable-decode): invalid byte sequence in %s on line 8

Warning: fwrite(): Stream filter (convert.quoted-printable-decode): invalid byte sequence in %s on line 8
false, false, 2, remove true => ""

Warning: fwrite(): Stream filter (convert.quoted-printable-decode): invalid byte sequence in %s on line 8
false, 2, remove true => "A"
-- a named break
8, remove true => "abXc"

Warning: fwrite(): Stream filter (convert.quoted-printable-decode): invalid byte sequence in %s on line 8
false, remove true => ""
4, remove true => "ab"
