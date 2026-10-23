--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A CurlHandle's record goes with the object, whether it was copied, added to a multi, given a share or callbacks, so making and dropping handles does not grow memory; a handle a multi still holds stays usable
--EXTENSIONS--
curl
--FILE--
<?php
/* A CurlHandle's record goes with the object: making and dropping handles does not grow memory. */
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
echo 'init: ', flat(function () { $c = curl_init('http://127.0.0.1:9/'); curl_setopt($c, CURLOPT_TIMEOUT, 1); }), "\n";
echo 'copy: ', flat(function () { $c = curl_init(); $d = curl_copy_handle($c); }), "\n";
echo 'in a multi: ', flat(function () { $m = curl_multi_init(); $c = curl_init(); curl_multi_add_handle($m, $c); curl_multi_remove_handle($m, $c); }), "\n";
echo 'with a share: ', flat(function () { $s = curl_share_init(); $c = curl_init(); curl_setopt($c, CURLOPT_SHARE, $s); }), "\n";
echo 'with callbacks: ', flat(function () { $c = curl_init(); curl_setopt($c, CURLOPT_WRITEFUNCTION, fn($h, $d) => strlen($d)); curl_setopt($c, CURLOPT_PRIVATE, 'p'); }), "\n";
/* a handle a multi holds stays usable after the script's own copy goes */
$m = curl_multi_init();
$c = curl_init('http://127.0.0.1:9/');
curl_setopt($c, CURLOPT_PRIVATE, 'kept');
curl_multi_add_handle($m, $c);
unset($c);
$hs = curl_multi_get_handles($m);
var_dump(count($hs), curl_getinfo($hs[0], CURLINFO_PRIVATE));
--EXPECT--
init: flat
copy: flat
in a multi: flat
with a share: flat
with callbacks: flat
int(1)
string(4) "kept"
