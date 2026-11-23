--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
hash(): gost (the standard's test S-boxes) and gost-crypto (CryptoPro), one-shot, incremental and as an HMAC
--FILE--
<?php
$inputs = ['', 'abc', 'message digest', str_repeat('U', 128), 'The quick brown fox jumps over the lazy dog', str_repeat('a', 31), str_repeat('b', 32), str_repeat('c', 33), str_repeat('d', 64), str_repeat('xyz ', 250), "\x00\xff\x80binary\x01"];
foreach (['gost', 'gost-crypto'] as $algo) {
    $out = [];
    foreach ($inputs as $in) $out[] = hash($algo, $in);
    $c = hash_init($algo); foreach (str_split(str_repeat('pqr', 77), 5) as $chunk) hash_update($c, $chunk);
    $out[] = hash_final($c);
    $out[] = hash_hmac($algo, 'data', 'key');
    $out[] = hash_hmac($algo, str_repeat('m', 100), str_repeat('k', 40));
    echo $algo, "\n", implode("\n", $out), "\n";
}
var_dump(in_array('gost-crypto', hash_hmac_algos()));
--EXPECT--
gost
ce85b99cc46752fffee35cab9a7b0278abb4c2d2055cff685af4912c49490f8d
f3134348c44fb1b2a277729e2285ebb5cb5e0f29c975bc753b70497c06a4d51d
ad4434ecb18f2c99b60cbe59ec3d2469582b65273f48de72db2fde16a4889a4d
53a3a3ed25180cef0c1d85a074273e551c25660a87062a52d926a9e8fe5733a4
77b7fa410c9ac58a25f49bca7d0468c9296529315eaca76bd1a10f376d1f4294
03840d6348763f11e28e7b1ecc4da0cdf7f898fa555b928ef684c6c5b8f46d9f
c006f16a00991518e17baa74e1f163b9d9d4968ef3a1361ca5fdb82e18868495
676c7de74c9b6a42d564566f99712458a3b57dfa4838354b15c393e8a3f14556
6a8cef1de4f75521a8007726721af52fa613cc5631b3ecd4fdd0f717adbd1cff
d561625e15588c550521a87e8c7d6348f594870a6bcf32d5adfa4c41dbb1efac
3660afc32804fe328d0d7b4e9f17cb7ca754563c139cbb33996c25265589a5ec
14e038b59a924091bb503e4c6317e628ba6f4e8dcf32de92f6e1b510f5c4501b
f367a3e254a7f04f743a51738fb1b67cd8c26a36ca7e52cac30014dd1ea10fd7
ff5ffa89e586534a613f312030256c23fb7439242ba8344ca502818716274192
gost-crypto
981e5f3ca30c841487830f84fb433e13ac1101569b9c13584ac483234cd656c0
b285056dbf18d7392d7677369524dd14747459ed8143997e163b2986f92fd42c
bc6041dd2aa401ebfa6e9886734174febdb4729aa972d60f549ac39b29721ba0
1c4ac7614691bbf427fa2316216be8f10d92edfd37cd1027514c1008f649c4e8
9004294a361a508c586fe53d1f1b02746765e71b765472786e4770d565830a76
8978e06b0ecf54ea81ec51ca4e02bcb4eb390b3f04cb5f65ee8de195ffae591b
7d9bfa0e3a7763e964a35003847150281c5c5114c44ba8e8802550bd9906dcc9
2b21d4af189c1893c773da4aa5982115ed90698f8689aa8c0f6f24adb0ef6dc1
513d6a177c22cb5e5f536e48730c446b3313978e29d1d2c2ea2c157e00f303c6
5a2b1a8288be13038a4de22e1e71026fd0c5ea883ef377bbd6f35951dcf9a661
53600184b1f315a9d97c8471c3a60d151f96b15dcb69a0d1eaafb866ba66046a
fb4b461f7982e3279abd7c046de39780451ac1860b309a8e143301882a3298a6
d6e0f95a97b7f449999503e247c78b8bdd2cef652097f893510c767166e66bf6
6fc49687b0d56e0fba798f56e4e5d187f959f7272c44b8004c07709e17ff0ea6
bool(true)
