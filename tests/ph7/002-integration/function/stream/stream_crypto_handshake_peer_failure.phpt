--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A TLS handshake whose peer resets, closes or answers in plain text is reported as php reports it: the socket's own error, nothing of the crypto layer's, or OpenSSL's text -- through stream_socket_client(), stream_socket_enable_crypto() and the https:// wrapper
--SKIPIF--
<?php
if (!function_exists('proc_open')) {
    echo "skip needs proc_open to spawn the peer";
} elseif (!extension_loaded('openssl')) {
    echo "skip needs openssl";
} elseif (stripos(PHP_OS, 'WIN') === 0) {
    echo "skip posix-only test harness";
}
?>
--FILE--
<?php
require __DIR__ . '/tls_server.inc';

$warn = array();
set_error_handler(function ($no, $msg) use (&$warn) {
    $warn[] = preg_replace('/:\d+([\/ ])/', ':PORT$1', $msg);
    return true;
});
function show($label, $result)
{
    global $warn;
    echo "$label: ", var_export($result, true), "\n";
    foreach ($warn as $w) {
        echo "  W: $w\n";
    }
    $warn = array();
}

$base = 20640;
foreach (array('reset', 'eof', 'plaintext') as $mode) {
    echo "== $mode\n";
    foreach (array('tls://', 'enable_crypto', 'https://') as $door) {
        $base += 4;
        $proc = null;
        $port = tls_test_server_start($proc, '', $mode, $base);
        if ($port === null) {
            echo "no listener\n";
            continue;
        }
        if ($door === 'tls://') {
            $c = stream_socket_client("tls://127.0.0.1:$port", $errno, $errstr, 5);
            show($door, array($c === false, $errno, $errstr));
        } elseif ($door === 'enable_crypto') {
            $c = stream_socket_client("tcp://127.0.0.1:$port", $errno, $errstr, 5);
            show($door, stream_socket_enable_crypto($c, true, STREAM_CRYPTO_METHOD_TLS_CLIENT));
        } else {
            $c = fopen("https://127.0.0.1:$port/", 'r');
            show($door, $c === false);
        }
        tls_test_server_stop($proc);
    }
}
--EXPECT--
== reset
tls://: array (
  0 => true,
  1 => 0,
  2 => '',
)
  W: stream_socket_client(): SSL: Connection reset by peer
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
enable_crypto: false
  W: stream_socket_enable_crypto(): SSL: Connection reset by peer
https://: true
  W: fopen(): SSL: Connection reset by peer
  W: fopen(): Failed to enable crypto
  W: fopen(https://127.0.0.1:PORT/): Failed to open stream: operation failed
== eof
tls://: array (
  0 => true,
  1 => 0,
  2 => '',
)
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
enable_crypto: false
https://: true
  W: fopen(): Failed to enable crypto
  W: fopen(https://127.0.0.1:PORT/): Failed to open stream: operation failed
== plaintext
tls://: array (
  0 => true,
  1 => 0,
  2 => '',
)
  W: stream_socket_client(): SSL operation failed with code 1. OpenSSL Error messages:
error:0A00010B:SSL routines::wrong version number
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
enable_crypto: false
  W: stream_socket_enable_crypto(): SSL operation failed with code 1. OpenSSL Error messages:
error:0A00010B:SSL routines::wrong version number
https://: true
  W: fopen(): SSL operation failed with code 1. OpenSSL Error messages:
error:0A00010B:SSL routines::wrong version number
  W: fopen(): Failed to enable crypto
  W: fopen(https://127.0.0.1:PORT/): Failed to open stream: operation failed
