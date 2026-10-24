--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PH7 / PHP: iconv_mime_encode() into ISO-2022-JP carries one shift state across the words, as php's single conversion descriptor does
--SKIPIF--
<?php
// The escapes and their E2BIG behaviour are glibc's; a php over another iconv
// (libiconv on macOS and Windows) answers its library's.
if (function_exists('zend_version') && (!defined('ICONV_IMPL') || ICONV_IMPL !== 'glibc')) {
    echo 'skip the oracle iconv is not glibc';
}
?>
--FILE--
<?php
/* ISO-2022-JP is the stateful case of php's MIME encoder: one conversion
 * descriptor serves the whole header, so its shift state runs from word to
 * word, and each word has to end back in ASCII. Base64 converts into the line's
 * room minus a reserve and flushes the shift back into the reserve; when it does
 * not fit, php resets, grows the reserve by four and converts the word again.
 * Quoted-printable flushes after every attempt and ignores a flush that does not
 * fit -- the descriptor then stays shifted, and the next attempt's kanji come out
 * with no shift in front of them, which is php's own answer and pinned here as
 * such. An escape glibc has room for is written even when the character after it
 * is not, so a word can end on a shift that opens and closes on nothing. */
/* php's "Unknown error" prints whatever errno the last libc call left (see the
 * iconv_mime_decode_errno twin pair), so the number is not pinned. */
set_error_handler(function ($no, $str) { echo '  (', preg_replace('/\(\d+\)$/', '(errno)', $str), ')'; return true; });
foreach ([20, 24, 25, 26, 27, 28, 29, 30, 33, 40] as $icmLen) {
    foreach (['B', 'Q'] as $icmScheme) {
        foreach (["_ ", "a\u{6f22}b", "\u{6f22}\u{5b57}", "a\u{3042}\u{3044}?\u{30a2}_x"] as $icmVal) {
            echo $icmLen, $icmScheme, ' ', json_encode($icmVal), ' ', var_export(iconv_mime_encode('X', $icmVal,
                ['input-charset' => 'UTF-8', 'output-charset' => 'ISO-2022-JP', 'scheme' => $icmScheme, 'line-length' => $icmLen]), true), "\n";
        }
    }
}
mt_srand(5);
for ($icmI = 0; $icmI < 40; $icmI++) {
    $icmVal = '';
    for ($icmK = mt_rand(1, 12); $icmK > 0; $icmK--) {
        $icmVal .= ['a', '=', "\x10", "\u{416}", "\u{44f}", "\u{3042}", "\u{6f22}", ' ', '?', '_'][mt_rand(0, 9)];
    }
    $icmLen = mt_rand(20, 76);
    $icmScheme = mt_rand(0, 1) ? 'B' : 'Q';
    echo $icmI, ' ', $icmLen, $icmScheme, ' ', var_export(@iconv_mime_encode('X', $icmVal,
        ['input-charset' => 'UTF-8', 'output-charset' => 'ISO-2022-JP', 'scheme' => $icmScheme, 'line-length' => $icmLen]), true), "\n";
}
?>
--EXPECT--
20B "_ "   (iconv_mime_encode(): Buffer length exceeded)false
20B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
20B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
20B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
20Q "_ "   (iconv_mime_encode(): Buffer length exceeded)false
20Q "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
20Q "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
20Q "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
24B "_ "   (iconv_mime_encode(): Buffer length exceeded)false
24B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
24B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
24B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
24Q "_ " 'X: 
 =?ISO-2022-JP?Q?=5F?=
 =?ISO-2022-JP?Q?=20?='
24Q "a\u6f22b" 'X: 
 =?ISO-2022-JP?Q?a?=
 =?ISO-2022-JP?Q?4A?=
 =?ISO-2022-JP?Q?b?='
24Q "\u6f22\u5b57" 'X: 
 =?ISO-2022-JP?Q?4A;z?='
24Q "a\u3042\u3044?\u30a2_x" 'X: 
 =?ISO-2022-JP?Q?a?=
 =?ISO-2022-JP?Q?$"$$?=
 =?ISO-2022-JP?Q?=3F?=
 =?ISO-2022-JP?Q?%"?=
 =?ISO-2022-JP?Q?=5Fx?='
25B "_ "   (iconv_mime_encode(): Buffer length exceeded)false
25B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
25B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
25B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
25Q "_ " 'X: 
 =?ISO-2022-JP?Q?=5F=20?='
25Q "a\u6f22b"   (iconv_mime_encode(): Unknown error (errno))false
25Q "\u6f22\u5b57" 'X: 
 =?ISO-2022-JP?Q?4A;z?='
25Q "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Unknown error (errno))false
26B "_ "   (iconv_mime_encode(): Buffer length exceeded)false
26B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
26B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
26B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
26Q "_ " 'X: 
 =?ISO-2022-JP?Q?=5F=20?='
26Q "a\u6f22b" 'X: 
 =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?=1B$B4A?=
 =?ISO-2022-JP?Q?b?='
26Q "\u6f22\u5b57" 'X: 
 =?ISO-2022-JP?Q?4A;z?='
26Q "a\u3042\u3044?\u30a2_x" 'X: 
 =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?$"$$?=
 =?ISO-2022-JP?Q?=3F?=
 =?ISO-2022-JP?Q?=1B$B%"?=
 =?ISO-2022-JP?Q?=5Fx?='
27B "_ " 'X: 
 =?ISO-2022-JP?B?XyA=?='
27B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
27B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
27B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
27Q "_ " 'X: =?ISO-2022-JP?Q?=5F=20?='
27Q "a\u6f22b" 'X: =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?=1B$B4A?=
 =?ISO-2022-JP?Q?b?='
27Q "\u6f22\u5b57" 'X: =?ISO-2022-JP?Q?4A;z?='
27Q "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?=1B$B$"?=
 =?ISO-2022-JP?Q?=1B$B$$?=
 =?ISO-2022-JP?Q?=1B(B=3F?=
 =?ISO-2022-JP?Q?=1B$B%"?=
 =?ISO-2022-JP?Q?=5Fx?='
28B "_ "   (iconv_mime_encode(): Buffer length exceeded)false
28B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
28B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
28B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
28Q "_ " 'X: =?ISO-2022-JP?Q?=5F=20?='
28Q "a\u6f22b" 'X: =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?=1B$B4A?=
 =?ISO-2022-JP?Q?b?='
28Q "\u6f22\u5b57" 'X: =?ISO-2022-JP?Q?4A;z?='
28Q "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?=1B$B$"$$?=
 =?ISO-2022-JP?Q?=1B(B=3F?=
 =?ISO-2022-JP?Q?=1B$B%"?=
 =?ISO-2022-JP?Q?=5Fx?='
29B "_ " 'X: =?ISO-2022-JP?B?XyA=?='
29B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
29B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
29B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
29Q "_ " 'X: =?ISO-2022-JP?Q?=5F=20?='
29Q "a\u6f22b" 'X: =?ISO-2022-JP?Q?a=1B$B4A?=
 =?ISO-2022-JP?Q?b?='
29Q "\u6f22\u5b57" 'X: =?ISO-2022-JP?Q?=1B$B4A?=
 =?ISO-2022-JP?Q?=1B$B;z?='
29Q "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?=1B$B$"$$?=
 =?ISO-2022-JP?Q?=3F=1B$B%"?=
 =?ISO-2022-JP?Q?=5Fx?='
30B "_ " 'X: =?ISO-2022-JP?B?XyA=?='
30B "a\u6f22b"   (iconv_mime_encode(): Buffer length exceeded)false
30B "\u6f22\u5b57"   (iconv_mime_encode(): Buffer length exceeded)false
30B "a\u3042\u3044?\u30a2_x"   (iconv_mime_encode(): Buffer length exceeded)false
30Q "_ " 'X: =?ISO-2022-JP?Q?=5F=20?='
30Q "a\u6f22b" 'X: =?ISO-2022-JP?Q?a=1B$B4A?=
 =?ISO-2022-JP?Q?b?='
30Q "\u6f22\u5b57" 'X: =?ISO-2022-JP?Q?=1B$B4A;z?='
30Q "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?Q?=1B(Ba?=
 =?ISO-2022-JP?Q?=1B$B$"$$?=
 =?ISO-2022-JP?Q?=3F=1B$B%"?=
 =?ISO-2022-JP?Q?=5Fx?='
33B "_ " 'X: =?ISO-2022-JP?B?XyA=?='
33B "a\u6f22b" 'X: =?ISO-2022-JP?B?YRskQhsoQg==?=
 =?ISO-2022-JP?B?GyRCNEEbKEI=?=
 =?ISO-2022-JP?B?Yg==?='
33B "\u6f22\u5b57" 'X: =?ISO-2022-JP?B?GyRCNEEbKEI=?=
 =?ISO-2022-JP?B?GyRCO3obKEI=?='
33B "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?B?YRskQhsoQg==?=
 =?ISO-2022-JP?B?GyRCJCIbKEI=?=
 =?ISO-2022-JP?B?GyRCJCQbKEI=?=
 =?ISO-2022-JP?B?PxskQhsoQg==?=
 =?ISO-2022-JP?B?GyRCJSIbKEI=?=
 =?ISO-2022-JP?B?X3g=?='
33Q "_ " 'X: =?ISO-2022-JP?Q?=5F=20?='
33Q "a\u6f22b" 'X: =?ISO-2022-JP?Q?a=1B$B4A?=
 =?ISO-2022-JP?Q?b?='
33Q "\u6f22\u5b57" 'X: =?ISO-2022-JP?Q?=1B$B4A;z?='
33Q "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?Q?a=1B$B$"$$?=
 =?ISO-2022-JP?Q?=3F=1B$B%"?=
 =?ISO-2022-JP?Q?=5Fx?='
40B "_ " 'X: =?ISO-2022-JP?B?XyA=?='
40B "a\u6f22b" 'X: =?ISO-2022-JP?B?YRskQjRBGyhC?=
 =?ISO-2022-JP?B?Yg==?='
40B "\u6f22\u5b57" 'X: =?ISO-2022-JP?B?GyRCNEE7ehsoQg==?='
40B "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?B?YRskQiQiJCQbKEI=?=
 =?ISO-2022-JP?B?PxskQiUiGyhCX3g=?='
40Q "_ " 'X: =?ISO-2022-JP?Q?=5F=20?='
40Q "a\u6f22b" 'X: =?ISO-2022-JP?Q?a=1B$B4A=1B(Bb?='
40Q "\u6f22\u5b57" 'X: =?ISO-2022-JP?Q?=1B$B4A;z=1B(B?='
40Q "a\u3042\u3044?\u30a2_x" 'X: =?ISO-2022-JP?Q?=1B(Ba=1B$B$"$$?=
 =?ISO-2022-JP?Q?=3F=1B$B%"=1B(B=5Fx?='
0 76Q 'X: =?ISO-2022-JP?Q?=1B$B\'q=1B(B=20=1B$B$"4A=1B(Ba=10=1B$B\'(=1B(B=3F=1B$B\'q?=
 =?ISO-2022-JP?Q?=5Fa=3D?='
1 71B 'X: =?ISO-2022-JP?B?GyRCJygbKEI=?='
2 32B 'X: =?ISO-2022-JP?B?XyA=?='
3 66B 'X: =?ISO-2022-JP?B?ID1fGyRCJyg0QSdxJ3EkIidxGyhC?='
4 57Q 'X: =?ISO-2022-JP?Q?=1B$B\'q$"=1B(B?='
5 42Q 'X: =?ISO-2022-JP?Q?=1B$B\'q=1B(B=20a=10?=
 =?ISO-2022-JP?Q?=5F=10?='
6 70B 'X: =?ISO-2022-JP?B?EA==?='
7 23Q   (iconv_mime_encode(): Buffer length exceeded)false
8 40B 'X: =?ISO-2022-JP?B?EBskQjRBGyhC?=
 =?ISO-2022-JP?B?ID0gYV8bJEInKBsoQg==?=
 =?ISO-2022-JP?B?X18=?='
9 36B 'X: =?ISO-2022-JP?B?GyRCJygbKEI=?=
 =?ISO-2022-JP?B?XyBfGyRCJ3EbKEI=?=
 =?ISO-2022-JP?B?EBskQidxGyhC?=
 =?ISO-2022-JP?B?YSAg?='
10 37B 'X: =?ISO-2022-JP?B?GyRCJygbKEI=?='
11 46Q 'X: =?ISO-2022-JP?Q?=10=3D=1B$B4A=1B(B=5F=10?=
 =?ISO-2022-JP?Q?=3D=10=3F=1B$B4A=1B(B=5Fa?=
 =?ISO-2022-JP?Q?=3D?='
12 58Q 'X: =?ISO-2022-JP?Q?=3D=5F=1B$B4A$"\'q=1B(B?='
13 59B 'X: =?ISO-2022-JP?B?GyRCNEEbKEJhXw==?='
14 72Q 'X: =?ISO-2022-JP?Q?=5F=1B$B\'q=1B(Ba=3Daa=1B$B$"=1B(B=3D=3F=3F?='
15 42B 'X: =?ISO-2022-JP?B?GyRCJ3EbKEJf?=
 =?ISO-2022-JP?B?GyRCJCIbKEI/IA==?=
 =?ISO-2022-JP?B?GyRCJCI0QRsoQmE=?='
16 21Q   (iconv_mime_encode(): Buffer length exceeded)false
17 21Q   (iconv_mime_encode(): Buffer length exceeded)false
18 21B   (iconv_mime_encode(): Buffer length exceeded)false
19 36Q 'X: =?ISO-2022-JP?Q?=1B$B4A\'q\'q?=
 =?ISO-2022-JP?Q?=5F?='
20 36B 'X: =?ISO-2022-JP?B?GyRCJ3EbKEI=?=
 =?ISO-2022-JP?B?GyRCJ3EkIhsoQg==?=
 =?ISO-2022-JP?B?GyRCJCIbKEI=?=
 =?ISO-2022-JP?B?YT8/?='
21 64Q 'X: =?ISO-2022-JP?Q?=3F=3F=3D=1B$B4A=1B(B=3Fa=1B$B4A=1B(B=10=10?=
 =?ISO-2022-JP?Q?=5F=3F=1B$B$"=1B(B?='
22 62B 'X: =?ISO-2022-JP?B?XxskQjRBNEE0QRsoQg==?='
23 70B 'X: =?ISO-2022-JP?B?IBskQicoGyhCX189IBA/XxskQidxJ3EncRsoQg==?='
24 62Q 'X: =?ISO-2022-JP?Q?=1B$B\'(=1B(Ba=1B$B\'q=1B(B=3D=1B$B\'(=1B(B?=
 =?ISO-2022-JP?Q?=3D=10=3D=1B$B\'(\'(=1B(B?='
25 45B 'X: =?ISO-2022-JP?B?IBskQicoNEEbKEJh?=
 =?ISO-2022-JP?B?GyRCJ3EbKEI/P189Pw==?='
26 38Q 'X: =?ISO-2022-JP?Q?=1B$B\'q=1B(B=10?='
27 48Q 'X: =?ISO-2022-JP?Q?=1B$B\'q=1B(Ba=3Da=1B$B4A?=
 =?ISO-2022-JP?Q?=3F?='
28 62B 'X: =?ISO-2022-JP?B?GyRCJygbKEI/ID9hPSA9?='
29 66Q 'X: =?ISO-2022-JP?Q?=3D=1B$B\'q=1B(B?='
30 22B   (iconv_mime_encode(): Buffer length exceeded)false
31 47B 'X: =?ISO-2022-JP?B?GyRCJCInKBsoQj8=?='
32 66Q 'X: =?ISO-2022-JP?Q?=1B$B\'(=1B(B=3D=1B$B\'($"=1B(B=3D?='
33 68B 'X: =?ISO-2022-JP?B?GyRCJygbKEI/EA==?='
34 56B 'X: =?ISO-2022-JP?B?PQ==?='
35 42B 'X: =?ISO-2022-JP?B?XxA9PRskQicoGyhC?=
 =?ISO-2022-JP?B?EBskQicoJCInKBsoQg==?=
 =?ISO-2022-JP?B?Pw==?='
36 74Q 'X: =?ISO-2022-JP?Q?=1B$B\'(=1B(Ba=3D=10=1B$B$"\'q4A=1B(B=10=1B$B\'q\'(\'q\'q?='
37 32Q 'X: =?ISO-2022-JP?Q?=1B(B=3F=20?=
 =?ISO-2022-JP?Q?=1B$B\'(\'(?=
 =?ISO-2022-JP?Q?=20=3Da=20=10?=
 =?ISO-2022-JP?Q?=1B$B4A=1B(B?='
38 62B 'X: =?ISO-2022-JP?B?PT8QEA==?='
39 57Q 'X: =?ISO-2022-JP?Q?=10=3F=1B$B\'(\'($"\'(=1B(B?='
