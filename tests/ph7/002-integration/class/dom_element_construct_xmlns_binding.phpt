--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
new DOMElement() binds the xmlns prefix and the xmlns namespace only to each other
--EXTENSIONS--
dom
--FILE--
<?php
$xmlnsUri = 'http://www.w3.org/2000/xmlns/';
$xmlUri = 'http://www.w3.org/XML/1998/namespace';
$cases = [
    ['xmlns:pin', $xmlnsUri],
    ['other:pin', $xmlnsUri],
    ['pin', $xmlnsUri],
    ['xmlns:pin', 'urn:board'],
    ['xml:pin', $xmlUri],
    ['xml:pin', 'urn:board'],
    ['b:pin', 'urn:board'],
];
foreach ($cases as [$name, $uri]) {
    try {
        $el = new DOMElement($name, 'x', $uri);
        echo "$name in $uri: ", $el->prefix, ' / ', $el->namespaceURI, "\n";
    } catch (DOMException $e) {
        echo "$name in $uri: ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
xmlns:pin in http://www.w3.org/2000/xmlns/: xmlns / http://www.w3.org/2000/xmlns/
other:pin in http://www.w3.org/2000/xmlns/: Namespace Error
pin in http://www.w3.org/2000/xmlns/:  / http://www.w3.org/2000/xmlns/
xmlns:pin in urn:board: Namespace Error
xml:pin in http://www.w3.org/XML/1998/namespace: Namespace Error
xml:pin in urn:board: Namespace Error
b:pin in urn:board: b / urn:board
