--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A refused selector names a number token as lexbor reads and writes it
--DESCRIPTION--
php's selector engine is lexbor, and the "Unexpected token" it names for a
number goes through lexbor's own strtod and dtoa, neither of them exact: the
strtod is the diy-fp fast path (0.30000000000000004 reads as
0.30000000000000007), the dtoa is plain Grisu2 (1e400, read as infinity,
prints as 1.797693134862316e+308), and the tokenizer keeps 128 digits and
drops the rest. Here the number went through libc and a shortest-digits
printer. Inside :nth-child() a float number or dimension, or an `n-…`
identifier that is not An+B, is named whole, where the digits up to the
point were read as an integer and the rest named on its own.
An+B values are lexbor's longs, a number clamped by its double and the
`n-…` digits refused once past LONG_MAX, and matched as lexbor does, in
doubles: an absurdly large coefficient selects nothing rather than overflow.
(A long is 32 bits on Windows, for lexbor as here, so no row sits between
the two widths.)
--FILE--
<?php
$d = Dom\HTMLDocument::createFromString('<p>x</p>', LIBXML_NOERROR);
function t($d, $sel) { try { $d->querySelector($sel); echo "$sel: ok\n"; } catch (Throwable $e) { echo "$sel: ", $e->getMessage(), "\n"; } }
foreach (['0.30000000000000004', '0.1', '1e400', '123456789012345678901234567890', '1.0000000000000002', '3.14159265358979323846', '-0.0', '+5', '1e-5', '.5e3', '12345678901234567', '0.1234567890123456789', '1E+21', '9007199254740993', '1.5em', '1e3px', '0.1%', '5e-324', '2.5e-324', '1e-400', '1e308', '1.7976931348623157e308', '4.9406564584124654e-324', '0.000001', '0.0000001', '1e21', '123456789012345678901', str_repeat('1', 130) . '.5', '1.' . str_repeat('1', 130), str_repeat('0', 136) . '1.5'] as $n) {
  t($d, "p $n");
}
foreach (['0.30000000000000004', '1e400', '1.0000000000000002', '3.14159265358979323846', '1e-5', '1E+21', '1.5n', '2n+1.5', '2n+1e3', '-1.5', '+1.5n+2', '1e3n', '2.0', '1.5%', '2n + 1.5', '-n+1.5', '1e3em', 'n-1x', 'n- 1.5', 'n+1.5', '2n-1e3', '2n- 1.5', 'n-1-', 'n-1_', '12345678901234567', 'n-1', '2n-1', '-n-3'] as $n) {
  t($d, "p:nth-child($n)");
}
mt_srand(7);
for ($i = 0; $i < 80; $i++) {
  $int = $i % 7 == 0 ? '' : substr(str_repeat('1234567890', 5), mt_rand(0, 9), mt_rand(1, 25));
  if ($i % 11 == 0) $int = str_repeat('0', mt_rand(1, 30)) . $int;
  $frac = mt_rand(0, 2) ? '.' . substr(str_repeat('9876543210', 5), mt_rand(0, 9), mt_rand(1, 25)) : '';
  if ($int === '' && $frac === '') $frac = '.5';
  $exp = mt_rand(0, 2) == 0 ? (['e', 'E'][mt_rand(0, 1)] . ['', '+', '-'][mt_rand(0, 2)] . mt_rand(0, 330)) : '';
  $sign = ['', '-', '+'][mt_rand(0, 2)];
  t($d, "p $sign$int$frac$exp");
}
$d2 = Dom\HTMLDocument::createFromString('<ul>' . str_repeat('<li>x</li>', 12) . '</ul>', LIBXML_NOERROR);
foreach (['12345678901234567', '99999999999999999999', '-99999999999999999999', '99999999999999999999n+1', 'n-99999999999999999999', 'n-9223372036854775808', '2n+99999999999999999999', '2n-99999999999999999999', '-99999999999999999999n+5', '3n+0', '-2n+7', '0n+4', 'odd', 'even', '-n+3', '5', '-3n-1', '1000000000000n+2', '2147483648n+1', 'n+2147483648'] as $n) {
  try { $r = $d2->querySelectorAll("li:nth-child($n)"); echo "$n: ok ", count($r), "\n"; } catch (Throwable $e) { echo "$n: ", $e->getMessage(), "\n"; }
}

--EXPECT--
p 0.30000000000000004: Invalid selector (Selectors. Unexpected token: 0.30000000000000007)
p 0.1: Invalid selector (Selectors. Unexpected token: 0.1)
p 1e400: Invalid selector (Selectors. Unexpected token: 1.797693134862316e+308)
p 123456789012345678901234567890: Invalid selector (Selectors. Unexpected token: 1.2345678901234568e+29)
p 1.0000000000000002: Invalid selector (Selectors. Unexpected token: 1.0000000000000003)
p 3.14159265358979323846: Invalid selector (Selectors. Unexpected token: 3.141592653589793)
p -0.0: Invalid selector (Selectors. Unexpected token: 0)
p +5: Invalid selector (Selectors. Unexpected token: 5)
p 1e-5: Invalid selector (Selectors. Unexpected token: 0.00001)
p .5e3: Invalid selector (Selectors. Unexpected token: 500)
p 12345678901234567: Invalid selector (Selectors. Unexpected token: 12345678901234566)
p 0.1234567890123456789: Invalid selector (Selectors. Unexpected token: 0.12345678901234568)
p 1E+21: Invalid selector (Selectors. Unexpected token: 1e+21)
p 9007199254740993: Invalid selector (Selectors. Unexpected token: 9007199254740992)
p 1.5em: Invalid selector (Selectors. Unexpected token: 1.5em)
p 1e3px: Invalid selector (Selectors. Unexpected token: 1000px)
p 0.1%: Invalid selector (Selectors. Unexpected token: 0.1%)
p 5e-324: Invalid selector (Selectors. Unexpected token: 5e-324)
p 2.5e-324: Invalid selector (Selectors. Unexpected token: 5e-324)
p 1e-400: Invalid selector (Selectors. Unexpected token: 0)
p 1e308: Invalid selector (Selectors. Unexpected token: 1e+308)
p 1.7976931348623157e308: Invalid selector (Selectors. Unexpected token: 1.7976931348623157e+308)
p 4.9406564584124654e-324: Invalid selector (Selectors. Unexpected token: 5e-324)
p 0.000001: Invalid selector (Selectors. Unexpected token: 0.000001)
p 0.0000001: Invalid selector (Selectors. Unexpected token: 1e-7)
p 1e21: Invalid selector (Selectors. Unexpected token: 1e+21)
p 123456789012345678901: Invalid selector (Selectors. Unexpected token: 123456789012345680000)
p 1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111.5: Invalid selector (Selectors. Unexpected token: 1.1111111111111113e+127)
p 1.1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111: Invalid selector (Selectors. Unexpected token: 1.1111111111111112)
p 00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001.5: Invalid selector (Selectors. Unexpected token: 0)
p:nth-child(0.30000000000000004): Invalid selector (Selectors. Unexpected token: 0.30000000000000007)
p:nth-child(1e400): Invalid selector (Selectors. Unexpected token: 1.797693134862316e+308)
p:nth-child(1.0000000000000002): Invalid selector (Selectors. Unexpected token: 1.0000000000000003)
p:nth-child(3.14159265358979323846): Invalid selector (Selectors. Unexpected token: 3.141592653589793)
p:nth-child(1e-5): Invalid selector (Selectors. Unexpected token: 0.00001)
p:nth-child(1E+21): Invalid selector (Selectors. Unexpected token: 1e+21)
p:nth-child(1.5n): Invalid selector (Selectors. Unexpected token: 1.5n)
p:nth-child(2n+1.5): Invalid selector (Selectors. Unexpected token: 1.5)
p:nth-child(2n+1e3): Invalid selector (Selectors. Unexpected token: 1000)
p:nth-child(-1.5): Invalid selector (Selectors. Unexpected token: -1.5)
p:nth-child(+1.5n+2): Invalid selector (Selectors. Unexpected token: 1.5n)
p:nth-child(1e3n): Invalid selector (Selectors. Unexpected token: 1000n)
p:nth-child(2.0): Invalid selector (Selectors. Unexpected token: 2)
p:nth-child(1.5%): Invalid selector (Selectors. Unexpected token: 1.5%)
p:nth-child(2n + 1.5): Invalid selector (Selectors. Unexpected token: 1.5)
p:nth-child(-n+1.5): Invalid selector (Selectors. Unexpected token: 1.5)
p:nth-child(1e3em): Invalid selector (Selectors. Unexpected token: 1000em)
p:nth-child(n-1x): Invalid selector (Selectors. Unexpected token: n-1x)
p:nth-child(n- 1.5): Invalid selector (Selectors. Unexpected token: 1.5)
p:nth-child(n+1.5): Invalid selector (Selectors. Unexpected token: 1.5)
p:nth-child(2n-1e3): Invalid selector (Selectors. Unexpected token: 2n-1e3)
p:nth-child(2n- 1.5): Invalid selector (Selectors. Unexpected token: 1.5)
p:nth-child(n-1-): Invalid selector (Selectors. Unexpected token: n-1-)
p:nth-child(n-1_): Invalid selector (Selectors. Unexpected token: n-1_)
p:nth-child(12345678901234567): ok
p:nth-child(n-1): ok
p:nth-child(2n-1): ok
p:nth-child(-n-3): ok
p 0000000000000000.876543210987: Invalid selector (Selectors. Unexpected token: 0.876543210987)
p +89012.876543210: Invalid selector (Selectors. Unexpected token: 89012.87654321)
p +8901234567890.32109876543210987654321e286: Invalid selector (Selectors. Unexpected token: 8.901234567890321e+298)
p 234567890.654e263: Invalid selector (Selectors. Unexpected token: 2.34567890654e+271)
p -456789E-315: Invalid selector (Selectors. Unexpected token: -4.56789e-310)
p +23456.7654321098765432109876: Invalid selector (Selectors. Unexpected token: 23456.765432109878)
p +345678901234567890: Invalid selector (Selectors. Unexpected token: 345678901234567900)
p -.5E-235: Invalid selector (Selectors. Unexpected token: -5e-236)
p +3: Invalid selector (Selectors. Unexpected token: 3)
p +1234567890123456.098765432109876543: Invalid selector (Selectors. Unexpected token: 1234567890123456)
p -34.210987654321098765e-230: Invalid selector (Selectors. Unexpected token: -3.42109876543211e-229)
p -0000002345678E-139: Invalid selector (Selectors. Unexpected token: -2.345678e-133)
p 0123.654: Invalid selector (Selectors. Unexpected token: 123.654)
p +8901234567890123456.987654321098765432: Invalid selector (Selectors. Unexpected token: 8901234567890124000)
p -.432: Invalid selector (Selectors. Unexpected token: -0.432)
p -0.654321: Invalid selector (Selectors. Unexpected token: -0.654321)
p -12345678901234567890: Invalid selector (Selectors. Unexpected token: -12345678901234567000)
p 901234567890.0987654321098765432109876e187: Invalid selector (Selectors. Unexpected token: 9.012345678900988e+198)
p -5678901E295: Invalid selector (Selectors. Unexpected token: -5.678901e+301)
p -89012345678901234567890.321E-200: Invalid selector (Selectors. Unexpected token: -8.901234567890124e-178)
p +6789012345678: Invalid selector (Selectors. Unexpected token: 6789012345678)
p +.210987654321: Invalid selector (Selectors. Unexpected token: 0.210987654321)
p 000000000000000000000000000000789012345678901234: Invalid selector (Selectors. Unexpected token: 789012345678901300)
p +78901234567890123456789: Invalid selector (Selectors. Unexpected token: 7.890123456789012e+22)
p 5.10987: Invalid selector (Selectors. Unexpected token: 5.10987)
p 789012345: Invalid selector (Selectors. Unexpected token: 789012345)
p -234567890123456e105: Invalid selector (Selectors. Unexpected token: -2.34567890123456e+119)
p +90123456789.21098765432109E-295: Invalid selector (Selectors. Unexpected token: 9.012345678921099e-285)
p +.5: Invalid selector (Selectors. Unexpected token: 0.5)
p +5678901234567890123456.8765432109876543210987: Invalid selector (Selectors. Unexpected token: 5.67890123456789e+21)
p +1.210e+8: Invalid selector (Selectors. Unexpected token: 121000000)
p 234567890123.987654321098765: Invalid selector (Selectors. Unexpected token: 234567890123.98764)
p -78901234567890123E+88: Invalid selector (Selectors. Unexpected token: -7.890123456789013e+104)
p -0000000000000000000000012345678901234567.098765432: Invalid selector (Selectors. Unexpected token: -12345678901234568)
p 345678901234.32109876543: Invalid selector (Selectors. Unexpected token: 345678901234.3211)
p .5: Invalid selector (Selectors. Unexpected token: 0.5)
p -1234567890: Invalid selector (Selectors. Unexpected token: -1234567890)
p +234567890123456789e+5: Invalid selector (Selectors. Unexpected token: 2.3456789012345679e+22)
p -567890123: Invalid selector (Selectors. Unexpected token: -567890123)
p -567890123456789012.54321098765: Invalid selector (Selectors. Unexpected token: -567890123456789000)
p -567890123456789: Invalid selector (Selectors. Unexpected token: -567890123456789)
p 89012345678901234567.9876543210987654321098765: Invalid selector (Selectors. Unexpected token: 89012345678901230000)
p -.5: Invalid selector (Selectors. Unexpected token: -0.5)
p -89012345678901: Invalid selector (Selectors. Unexpected token: -89012345678901)
p -000000000000000000000000000567890123.21098765432109876e-20: Invalid selector (Selectors. Unexpected token: -5.6789012321098765e-12)
p -678901.210987654321e+308: Invalid selector (Selectors. Unexpected token: -1.797693134862316e+308)
p -90123456789012: Invalid selector (Selectors. Unexpected token: -90123456789012)
p +1234567890.76543210987654321098765: Invalid selector (Selectors. Unexpected token: 1234567890.7654322)
p -234567890123456789.98765e-185: Invalid selector (Selectors. Unexpected token: -2.345678901234568e-168)
p .6E151: Invalid selector (Selectors. Unexpected token: 6e+150)
p -890123456789.9876543210987654321098765: Invalid selector (Selectors. Unexpected token: -890123456789.9877)
p +012345678901234567890123.32109876543: Invalid selector (Selectors. Unexpected token: 1.2345678901234568e+22)
p 78901.76543: Invalid selector (Selectors. Unexpected token: 78901.76543)
p 890.9876543: Invalid selector (Selectors. Unexpected token: 890.9876543)
p +567890123.109876543210987654321: Invalid selector (Selectors. Unexpected token: 567890123.1098765)
p -000000000000456789012345.32109876543210987e128: Invalid selector (Selectors. Unexpected token: -4.567890123453211e+139)
p +.8765432109876543210987: Invalid selector (Selectors. Unexpected token: 0.8765432109876543)
p -34.10987654321098765432109: Invalid selector (Selectors. Unexpected token: -34.10987654321099)
p -78: Invalid selector (Selectors. Unexpected token: -78)
p +90123.098765432109876: Invalid selector (Selectors. Unexpected token: 90123.0987654321)
p 567890123456789012.21098765E-73: Invalid selector (Selectors. Unexpected token: 5.67890123456789e-56)
p -9012345678.3210987654321098765432109: Invalid selector (Selectors. Unexpected token: -9012345678.321099)
p 5678901.098765432109876543210: Invalid selector (Selectors. Unexpected token: 5678901.098765432)
p -.765432109: Invalid selector (Selectors. Unexpected token: -0.765432109)
p 6789012345678901234.4: Invalid selector (Selectors. Unexpected token: 6789012345678901000)
p -78901: Invalid selector (Selectors. Unexpected token: -78901)
p -00000000008901234567890123456789012: Invalid selector (Selectors. Unexpected token: -8.901234567890123e+24)
p -789.4321098765432109E288: Invalid selector (Selectors. Unexpected token: -7.894321098765432e+290)
p +34567890123456789: Invalid selector (Selectors. Unexpected token: 34567890123456789)
p 3456789012345.9876543210: Invalid selector (Selectors. Unexpected token: 3456789012345.988)
p -.7654321098: Invalid selector (Selectors. Unexpected token: -0.7654321098)
p 3456789012.2109: Invalid selector (Selectors. Unexpected token: 3456789012.2109)
p -7890123456789012345678.6543210987654321098765e132: Invalid selector (Selectors. Unexpected token: -7.890123456789012e+153)
p -3456789012345678901.65432109876543210: Invalid selector (Selectors. Unexpected token: -3456789012345679000)
p +567890.098765: Invalid selector (Selectors. Unexpected token: 567890.098765)
p 678901234567890123456789: Invalid selector (Selectors. Unexpected token: 6.789012345678902e+23)
p 90123456789: Invalid selector (Selectors. Unexpected token: 90123456789)
p +00000000.32109876543: Invalid selector (Selectors. Unexpected token: 0.32109876543)
p 7890123.6543210987654321098e82: Invalid selector (Selectors. Unexpected token: 7.8901236543211e+88)
p +90123456789012345678: Invalid selector (Selectors. Unexpected token: 90123456789012350000)
12345678901234567: ok 0
99999999999999999999: ok 0
-99999999999999999999: ok 0
99999999999999999999n+1: ok 1
n-99999999999999999999: Invalid selector (Selectors. Unexpected token: n-99999999999999999999)
n-9223372036854775808: Invalid selector (Selectors. Unexpected token: n-9223372036854775808)
2n+99999999999999999999: ok 0
2n-99999999999999999999: Invalid selector (Selectors. Unexpected token: 2n-99999999999999999999)
-99999999999999999999n+5: ok 1
3n+0: ok 4
-2n+7: ok 4
0n+4: ok 1
odd: ok 6
even: ok 6
-n+3: ok 3
5: ok 1
-3n-1: ok 0
1000000000000n+2: ok 1
2147483648n+1: ok 1
n+2147483648: ok 0
