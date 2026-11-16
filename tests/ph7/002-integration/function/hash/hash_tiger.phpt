--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
hash()'s six tiger variants
--FILE--
<?php
// Tiger, 3 and 4 passes, at the block edges of its 8-byte length field, through
// every door that takes an algorithm.
$s = '';
for ($i = 0; $i < 140; $i++) $s .= chr(($i * 53 + 7) & 255);
foreach (['tiger128,3', 'tiger160,3', 'tiger192,3', 'tiger128,4', 'tiger160,4', 'tiger192,4'] as $a) {
    echo "-- $a\n";
    foreach ([0, 3, 55, 56, 57, 63, 64, 65, 120, 140] as $n) {
        echo str_pad($n, 3, ' ', STR_PAD_LEFT), ' ', hash($a, substr($s, 0, $n)), "\n";
    }
    $c = hash_init($a);
    foreach (str_split($s, 9) as $p) hash_update($c, $p);
    $parked = unserialize(serialize(hash_copy($c)));
    echo hash_final($c) === hash_final($parked) ? "incremental and resumed agree\n" : "differ\n";
    echo hash_hmac($a, 'data', 'key'), "\n";
}
echo hash_pbkdf2('tiger192,3', 'password', 'salt', 2, 20), "\n";
var_dump(array_values(array_filter(hash_algos(), fn($n) => str_starts_with($n, 'tiger'))));
--EXPECT--
-- tiger128,3
  0 3293ac630c13f0245f92bbb1766e1616
  3 c96a4f713475e7b3584fc982e550fac0
 55 8f6c62560397f53dcb129ccacc50fa57
 56 fd0e2399003efc37a548246dcb1d6c8b
 57 a78f26935d133ad1e09517e4adc319eb
 63 eb5ae8aa623e820864ceca37232f0f5f
 64 baaa0ad8f98436bedf48cf590c1e32cd
 65 03deb989787703681663d74894c1be17
120 41fef328769503328cf4c16b2da8e3f7
140 e7f144996041c0915d150dc0bb6211cb
incremental and resumed agree
1c57221daef748acadf004e08c6f08b6
-- tiger160,3
  0 3293ac630c13f0245f92bbb1766e16167a4e5849
  3 c96a4f713475e7b3584fc982e550fac01118ed35
 55 8f6c62560397f53dcb129ccacc50fa57e74b5ac1
 56 fd0e2399003efc37a548246dcb1d6c8b073d6ad7
 57 a78f26935d133ad1e09517e4adc319ebf66099d7
 63 eb5ae8aa623e820864ceca37232f0f5f164e04c8
 64 baaa0ad8f98436bedf48cf590c1e32cdeef08bae
 65 03deb989787703681663d74894c1be171e2ce41c
120 41fef328769503328cf4c16b2da8e3f761214138
140 e7f144996041c0915d150dc0bb6211cb0f995b84
incremental and resumed agree
dafeb72ba9a67689d3e4b6582c589c72c8540013
-- tiger192,3
  0 3293ac630c13f0245f92bbb1766e16167a4e58492dde73f3
  3 c96a4f713475e7b3584fc982e550fac01118ed35c103c7b8
 55 8f6c62560397f53dcb129ccacc50fa57e74b5ac1383acf3c
 56 fd0e2399003efc37a548246dcb1d6c8b073d6ad780a87d09
 57 a78f26935d133ad1e09517e4adc319ebf66099d7ae9a05b8
 63 eb5ae8aa623e820864ceca37232f0f5f164e04c8507ca16f
 64 baaa0ad8f98436bedf48cf590c1e32cdeef08baec2df16a8
 65 03deb989787703681663d74894c1be171e2ce41c61a57729
120 41fef328769503328cf4c16b2da8e3f761214138bea14717
140 e7f144996041c0915d150dc0bb6211cb0f995b84354a5f25
incremental and resumed agree
3b601a530cbfa35f7c433f2574e1d188dfa4d35ed5297a68
-- tiger128,4
  0 24cc78a7f6ff3546e7984e59695ca13d
  3 037cdcb6ea8020ee62b0cab2ccd36641
 55 5e5a90fbac51c416a55915b10c3d694e
 56 c1542d65efd37bcd31e1c2eed8ffb982
 57 ff51d6933dfe5afeb600d7776f648f21
 63 9f8e1aa47f1fbfe3be5baa12b0a33874
 64 cc7fda267fed8f7fb08fa8af354116e5
 65 4a722c1eb57abdd0fc25a87677dc969d
120 7b3993c4a35609301e9d699a4e11f5ad
140 ece1ba925e292f26ee1c0cd8c98a88a1
incremental and resumed agree
cc2c6d31a589cab47f09390df815fe0d
-- tiger160,4
  0 24cc78a7f6ff3546e7984e59695ca13d804e0b68
  3 037cdcb6ea8020ee62b0cab2ccd366411ccfbe49
 55 5e5a90fbac51c416a55915b10c3d694eb5c19c18
 56 c1542d65efd37bcd31e1c2eed8ffb98276ccd9b2
 57 ff51d6933dfe5afeb600d7776f648f2117b2713b
 63 9f8e1aa47f1fbfe3be5baa12b0a338748ffd73ed
 64 cc7fda267fed8f7fb08fa8af354116e51ad3c473
 65 4a722c1eb57abdd0fc25a87677dc969dac1f6e3a
120 7b3993c4a35609301e9d699a4e11f5ad2f334887
140 ece1ba925e292f26ee1c0cd8c98a88a12792053a
incremental and resumed agree
f5770c83b16daa035aa9a276b4572e995bd9e419
-- tiger192,4
  0 24cc78a7f6ff3546e7984e59695ca13d804e0b686e255194
  3 037cdcb6ea8020ee62b0cab2ccd366411ccfbe494f0b4190
 55 5e5a90fbac51c416a55915b10c3d694eb5c19c1843b31262
 56 c1542d65efd37bcd31e1c2eed8ffb98276ccd9b2d57addd4
 57 ff51d6933dfe5afeb600d7776f648f2117b2713bee8ca555
 63 9f8e1aa47f1fbfe3be5baa12b0a338748ffd73ed77ce29a9
 64 cc7fda267fed8f7fb08fa8af354116e51ad3c47313bf52bc
 65 4a722c1eb57abdd0fc25a87677dc969dac1f6e3ab757c8e9
120 7b3993c4a35609301e9d699a4e11f5ad2f334887c574f9df
140 ece1ba925e292f26ee1c0cd8c98a88a12792053ac78d6931
incremental and resumed agree
90dd7766064fe8d1921263f2079308b745c6adc333176914
fec56ca0fa4266c06152
array(6) {
  [0]=>
  string(10) "tiger128,3"
  [1]=>
  string(10) "tiger160,3"
  [2]=>
  string(10) "tiger192,3"
  [3]=>
  string(10) "tiger128,4"
  [4]=>
  string(10) "tiger160,4"
  [5]=>
  string(10) "tiger192,4"
}
