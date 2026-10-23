--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A TLS client verifies its peer as php does: the chain inside the handshake (allow_self_signed forgives a self-signed leaf), then the peer's NAME by php's own subjectAltName/CN matcher -- which runs even with verify_peer off
--SKIPIF--
<?php
if (!function_exists('proc_open')) {
    echo "skip needs proc_open to spawn the listener";
} elseif (!function_exists('openssl_csr_sign')) {
    echo "skip needs openssl to mint throwaway certificates";
} elseif (stripos(PHP_OS, 'WIN') === 0) {
    echo "skip posix-only test harness";
}
?>
--FILE--
<?php
require __DIR__ . '/tls_server.inc';

$warn = array();
set_error_handler(function ($no, $msg) use (&$warn) {
    $warn[] = preg_replace('/:\d+ /', ':PORT ', $msg);
    return true;
});

/* A self-signed certificate for `localhost`, optionally naming services in a
 * subjectAltName -- written through a config of its own, the only way php's
 * openssl_csr_sign() takes an extension. */
function mint($path, $san = null)
{
    $cnf = tempnam(sys_get_temp_dir(), 'phlvcnf');
    file_put_contents($cnf, "[req]\ndistinguished_name=dn\n[dn]\n[v3]\n"
        . ($san === null ? "basicConstraints=CA:FALSE\n" : "subjectAltName=$san\n"));
    $key = openssl_pkey_new(array('private_key_bits' => 2048, 'private_key_type' => OPENSSL_KEYTYPE_RSA));
    $csr = openssl_csr_new(array('commonName' => 'localhost'), $key,
        array('digest_alg' => 'sha256', 'config' => $cnf));
    $crt = openssl_csr_sign($csr, null, $key, 2,
        array('digest_alg' => 'sha256', 'config' => $cnf, 'x509_extensions' => 'v3'));
    openssl_x509_export($crt, $pem);
    openssl_pkey_export($key, $pk, null, array('config' => $cnf));
    unlink($cnf);
    return file_put_contents($path, $pem . $pk) !== false;
}

$cn = tempnam(sys_get_temp_dir(), 'phlvcn') . '.pem';
$san = tempnam(sys_get_temp_dir(), 'phlvsan') . '.pem';
$ip = tempnam(sys_get_temp_dir(), 'phlvip') . '.pem';
var_dump(mint($cn), mint($san, 'DNS:*.example.com,DNS:host.test'), mint($ip, 'IP:127.0.0.1'));

$cases = array(
    array('cn', array()),
    array('cn', array('verify_peer' => false)),
    array('cn', array('verify_peer' => false, 'peer_name' => 'LOCALHOST')),
    array('cn', array('allow_self_signed' => true)),
    array('cn', array('allow_self_signed' => true, 'peer_name' => 'localhost')),
    array('cn', array('cafile' => $cn, 'peer_name' => 'localhost')),
    array('cn', array('cafile' => $cn, 'peer_name' => 'other')),
    array('cn', array('verify_peer' => false, 'verify_peer_name' => false)),
    array('cn', array('verify_peer' => false, 'capture_peer_cert' => true)),
    array('san', array('verify_peer' => false, 'peer_name' => 'localhost')),
    array('san', array('verify_peer' => false, 'peer_name' => 'a.example.com')),
    array('san', array('verify_peer' => false, 'peer_name' => 'a.b.example.com')),
    array('san', array('verify_peer' => false, 'peer_name' => 'example.com')),
    array('san', array('verify_peer' => false, 'peer_name' => 'HOST.TEST')),
    array('ip', array('verify_peer' => false)),
    array('ip', array('verify_peer' => false, 'peer_name' => '127.0.0.2')),
);
$base = 20900;
foreach ($cases as $case) {
    list($which, $ssl) = $case;
    $pem = $$which;
    $base += 4;
    $proc = null;
    $port = tls_test_server_start($proc, $pem, 'tls', $base);
    if ($port === null) {
        echo "no listener\n";
        continue;
    }
    $show = $ssl;
    if (isset($show['cafile'])) {
        $show['cafile'] = "<$which>";
    }
    echo "-- $which ", json_encode($show), "\n";
    $ctx = stream_context_create(array('ssl' => $ssl));
    $c = stream_socket_client("tls://127.0.0.1:$port", $errno, $errstr, 5, STREAM_CLIENT_CONNECT, $ctx);
    if ($c) {
        fwrite($c, 'hi');
        fclose($c);
    }
    echo '  ', $c ? 'connected' : 'refused', "\n";
    if (isset($ssl['capture_peer_cert'])) {
        $opts = stream_context_get_options($ctx);
        echo '  captured: ', isset($opts['ssl']['peer_certificate']) ? 'yes' : 'no', "\n";
    }
    foreach ($warn as $w) {
        echo "  W: $w\n";
    }
    $warn = array();
    tls_test_server_stop($proc);
}
unlink($cn);
unlink($san);
unlink($ip);
--EXPECT--
bool(true)
bool(true)
bool(true)
-- cn []
  refused
  W: stream_socket_client(): SSL operation failed with code 1. OpenSSL Error messages:
error:0A000086:SSL routines::certificate verify failed
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- cn {"verify_peer":false}
  refused
  W: stream_socket_client(): Peer certificate CN=`localhost' did not match expected CN=`127.0.0.1'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- cn {"verify_peer":false,"peer_name":"LOCALHOST"}
  connected
-- cn {"allow_self_signed":true}
  refused
  W: stream_socket_client(): Peer certificate CN=`localhost' did not match expected CN=`127.0.0.1'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- cn {"allow_self_signed":true,"peer_name":"localhost"}
  connected
-- cn {"cafile":"<cn>","peer_name":"localhost"}
  connected
-- cn {"cafile":"<cn>","peer_name":"other"}
  refused
  W: stream_socket_client(): Peer certificate CN=`localhost' did not match expected CN=`other'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- cn {"verify_peer":false,"verify_peer_name":false}
  connected
-- cn {"verify_peer":false,"capture_peer_cert":true}
  refused
  captured: yes
  W: stream_socket_client(): Peer certificate CN=`localhost' did not match expected CN=`127.0.0.1'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- san {"verify_peer":false,"peer_name":"localhost"}
  refused
  W: stream_socket_client(): Peer certificate subjectAltName did not match expected name `localhost'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- san {"verify_peer":false,"peer_name":"a.example.com"}
  connected
-- san {"verify_peer":false,"peer_name":"a.b.example.com"}
  refused
  W: stream_socket_client(): Peer certificate subjectAltName did not match expected name `a.b.example.com'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- san {"verify_peer":false,"peer_name":"example.com"}
  refused
  W: stream_socket_client(): Peer certificate subjectAltName did not match expected name `example.com'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
-- san {"verify_peer":false,"peer_name":"HOST.TEST"}
  connected
-- ip {"verify_peer":false}
  connected
-- ip {"verify_peer":false,"peer_name":"127.0.0.2"}
  refused
  W: stream_socket_client(): Peer certificate CN=`localhost' did not match expected CN=`127.0.0.2'
  W: stream_socket_client(): Failed to enable crypto
  W: stream_socket_client(): Unable to connect to tls://127.0.0.1:PORT (Unknown error)
