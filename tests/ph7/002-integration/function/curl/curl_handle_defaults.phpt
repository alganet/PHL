--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/curl: a new (or reset) handle takes php's defaults -- 20 redirects, and the CA bundle the ini names
--DESCRIPTION--
php sets its own defaults on every handle curl_init() makes and curl_reset()
clears: at most 20 redirects followed (libcurl's own cap is 30, so a redirect
loop ended later here, after 30), and the CA bundle openssl.cafile names --
else curl.cainfo, ext/curl's one directive, which was unknown here -- as
CURLOPT_CAINFO. A bundle that cannot be read fails the TLS setup naming it.
--SKIPIF--
<?php
if (!extension_loaded('curl')) {
    echo "skip ext/curl not available";
} elseif (!function_exists('proc_open') || stripos(PHP_OS, 'WIN') === 0) {
    echo "skip needs proc_open to spawn the test server";
}
?>
--INI--
curl.cainfo=/nonexistent/phlt-curl-ca.pem
--FILE--
<?php
require __DIR__ . '/http_server.inc';

$port = curl_test_server_start($proc, 19760);
if ($port === null) {
    echo "server did not start\n";
    return;
}
$base = 'http://127.0.0.1:' . $port;

echo "-- a redirect loop\n";
$h = curl_init($base . '/loop');
curl_setopt($h, CURLOPT_RETURNTRANSFER, true);
curl_setopt($h, CURLOPT_FOLLOWLOCATION, true);
curl_setopt($h, CURLOPT_TIMEOUT, 10);
var_dump(curl_exec($h), curl_errno($h), curl_error($h), curl_getinfo($h, CURLINFO_REDIRECT_COUNT));
echo "-- the same after curl_reset()\n";
curl_reset($h);
curl_setopt($h, CURLOPT_URL, $base . '/loop');
curl_setopt($h, CURLOPT_RETURNTRANSFER, true);
curl_setopt($h, CURLOPT_FOLLOWLOCATION, true);
curl_setopt($h, CURLOPT_TIMEOUT, 10);
var_dump(curl_exec($h), curl_errno($h), curl_getinfo($h, CURLINFO_REDIRECT_COUNT));

echo "-- the directive\n";
var_dump(ini_get('curl.cainfo'), ini_get_all('curl'));

echo "-- the bundle curl.cainfo names\n";
$s = curl_init('https://127.0.0.1:' . $port . '/echo');
curl_setopt($s, CURLOPT_RETURNTRANSFER, true);
curl_setopt($s, CURLOPT_TIMEOUT, 5);
var_dump(curl_exec($s), curl_errno($s), curl_error($s));

echo "-- openssl.cafile comes first\n";
$code = '$s = curl_init("https://127.0.0.1:' . $port . '/echo"); curl_setopt($s, CURLOPT_RETURNTRANSFER, true);'
    . ' curl_setopt($s, CURLOPT_TIMEOUT, 5); curl_exec($s); echo curl_errno($s), " ", curl_error($s), "\n";';
passthru(escapeshellarg(getenv('PHPT_TARGET_EXECUTABLE') ?: PHP_BINARY)
    . ' -d curl.cainfo=/nonexistent/phlt-curl-ca.pem -d openssl.cafile=/nonexistent/phlt-openssl-ca.pem -r '
    . escapeshellarg($code));

curl_test_server_stop($proc, $port);
?>
--EXPECT--
-- a redirect loop
bool(false)
int(47)
string(31) "Maximum (20) redirects followed"
int(20)
-- the same after curl_reset()
bool(false)
int(47)
int(20)
-- the directive
string(29) "/nonexistent/phlt-curl-ca.pem"
array(1) {
  ["curl.cainfo"]=>
  array(3) {
    ["global_value"]=>
    string(29) "/nonexistent/phlt-curl-ca.pem"
    ["local_value"]=>
    string(29) "/nonexistent/phlt-curl-ca.pem"
    ["access"]=>
    int(4)
  }
}
-- the bundle curl.cainfo names
bool(false)
int(77)
string(61) "error setting certificate file: /nonexistent/phlt-curl-ca.pem"
-- openssl.cafile comes first
77 error setting certificate file: /nonexistent/phlt-openssl-ca.pem