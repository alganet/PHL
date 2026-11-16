--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
hash('whirlpool') and the hash family's other doors
--FILE--
<?php
// Whirlpool (ISO/IEC 10118-3): the block edges of its 32-byte length field,
// every door that takes an algorithm, and a context resumed across serialize().
$s = '';
for ($i = 0; $i < 200; $i++) $s .= chr(($i * 37 + 11) & 255);
foreach ([0, 1, 3, 31, 32, 33, 63, 64, 65, 127, 128, 129, 200] as $n) {
    echo str_pad($n, 3, ' ', STR_PAD_LEFT), ' ', hash('whirlpool', substr($s, 0, $n)), "\n";
}
echo hash('whirlpool', 'abc', true) === hex2bin(hash('whirlpool', 'abc')) ? "raw ok\n" : "raw differs\n";
echo hash_hmac('whirlpool', 'data', 'key'), "\n";
echo hash_hmac('whirlpool', 'data', str_repeat('k', 100)), "\n";
echo hash_pbkdf2('whirlpool', 'password', 'salt', 2, 40), "\n";
echo bin2hex(hash_hkdf('whirlpool', 'ikm', 24, 'info', 'salt')), "\n";
$c = hash_init('whirlpool');
foreach (str_split($s, 7) as $p) hash_update($c, $p);
$copy = hash_copy($c);
$parked = unserialize(serialize($c));
echo hash_final($c), "\n", hash_final($copy) === hash_final($parked) ? "copy and resumed agree\n" : "differ\n";
var_dump(in_array('whirlpool', hash_algos(), true), in_array('whirlpool', hash_hmac_algos(), true));
--EXPECT--
  0 19fa61d75522a4669b44e39c1d2e1726c530232130d407f89afee0964997f7a73e83be698b288febcf88e3e03c4f0757ea8964e59b63d93708b138cc42a66eb3
  1 d48f40e70ad5954ff6f90b897b0c2f67673b47d45cc41a08a7be1ba758e7ee94fb8da51f941759f630be22b436a3f1096f27eba43c32a6f1a2ea83d2702aeddf
  3 34d280b5768363c62e8f281457ce4722c08bafada07cd50bea4a7bb1e2eeb009d6af69ee33ce105e95f17956ec400fab9f776c6b5cc071c80933610c28f3ae98
 31 246dadb3fa098c97fd1d9e9154389a85e38e32f3ca81b10db2f8eee477f7d419bb3417bc0fb1eb1f032323880800dcb29ce16c2ac45bac3b7ac7718eb382f98a
 32 11999c3ed9226a52a6e0bb053f90ceca9691c01d1fb9c7a77568150d57e4bcab67952a0997a49ec8bf32cd1694676aa740b57f4a6ca9d88ccd32e07f1288870a
 33 959f10b5cda114028fb57f1a9d70530f11141402d520834b2425c0aa85eeb0e8d75aec195f35198164a67acb5dc1e5dc7a5a2a147b111d151e3fe236fcfb0c6c
 63 f90db3c3814487029d57c67bf5bdbc8acea8780aa92148e3991a05f4f5a06c2d19e4d40179809589e3d59e4d261b31a233be8cba9cca6bbfa7e20e5359a59e74
 64 ac6a9947879a713624d8a4e4cd266d0ed03c23d98140e234a6602e7acfad2b4d305c4d0af5e1ffe92d54508dc5257da19bca0e5b70be27b7a89556c9e5d9472b
 65 1876928f678f4d1c9275ab13594f027cf0c3b2418b5036fbd7381f67f31fb457f2a64af98da320c8650046686a79e8fa51bec3065ab641c2336677ef5b640a61
127 29b1a0232359b9402a9095a7ed257cb14f46e029e8bc80d8445a46bf4140baaa4d323e1683f72afe590288abee6927b7737d531743b3c8a1ae6939d3108c46ca
128 cd9a4c5686553c1527e054b41be3ed8202f79b7344c2ec79eea38463052ca6ce62b80a238d3f6205fcc324ceb096840b6169fb98ace881a25126163dbf620a0d
129 8f5212becc4c499186f68a497f701ce571dd40377eb17ea538b67d0dc081dfb81a689d9b878a734275aa0e351f39efbd8d0030aae0ce96b09418fc16b0bc0c8d
200 508c13be7bca02387c4a7961776f4f39a3bda40decffa3cb903984a95891268da10f2c73aed203f6fb2c5634da010632166c92aea2f45f7024236c75673c1bb5
raw ok
b4e2eda195b73dc575dba976e026d21b7e78d1d76e7995e76c1a1459e2010e1c6c653f2eedb0f08f9b6ae0b0be8af6e8c05d971498cada9bd50974ecbcde1562
11a882d1fb5313a682aa9af679856736338cebe54722868cb533dc140f3a9a5eae73daaf43ab834bdacf1c1187e995837cefe6f129a18066e192c8beaf480d81
110b2e4266f03c334f6085bf421a68d6976a2f76
9c2b509242a9a9bc091063b62927cba8d12fb5179d0e741f
508c13be7bca02387c4a7961776f4f39a3bda40decffa3cb903984a95891268da10f2c73aed203f6fb2c5634da010632166c92aea2f45f7024236c75673c1bb5
copy and resumed agree
bool(true)
bool(true)
