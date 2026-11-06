--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Class|string parameter refuses an object of another class that is not Stringable
--FILE--
<?php
// A `Class|string` parameter takes an instance of the class, or a string --
// which an object only is when it is Stringable. Any other object is php's
// TypeError naming its class.
class Label { public function __toString(): string { return 'not a certificate'; } }
$calls = [
    'openssl_x509_parse' => fn($v) => openssl_x509_parse($v),
    'openssl_x509_read' => fn($v) => openssl_x509_read($v),
    'openssl_x509_fingerprint' => fn($v) => openssl_x509_fingerprint($v),
    'openssl_csr_get_subject' => fn($v) => openssl_csr_get_subject($v),
    'ReflectionClass::isSubclassOf' => fn($v) => (new ReflectionClass('ArrayObject'))->isSubclassOf($v),
    'ReflectionClass::implementsInterface' => fn($v) => (new ReflectionClass('ArrayObject'))->implementsInterface($v),
];
foreach ($calls as $label => $f) {
    try {
        var_dump($f(new ArrayIterator([])));
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
// a Stringable object goes through as its string
var_dump(@openssl_x509_parse(new Label));
--EXPECT--
openssl_x509_parse(): Argument #1 ($certificate) must be of type OpenSSLCertificate|string, ArrayIterator given
openssl_x509_read(): Argument #1 ($certificate) must be of type OpenSSLCertificate|string, ArrayIterator given
openssl_x509_fingerprint(): Argument #1 ($certificate) must be of type OpenSSLCertificate|string, ArrayIterator given
openssl_csr_get_subject(): Argument #1 ($csr) must be of type OpenSSLCertificateSigningRequest|string, ArrayIterator given
ReflectionClass::isSubclassOf(): Argument #1 ($class) must be of type ReflectionClass|string, ArrayIterator given
ReflectionClass::implementsInterface(): Argument #1 ($interface) must be of type ReflectionClass|string, ArrayIterator given
bool(false)
