--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument and Dom\XMLDocument::createFromFile() refuse a path spelling %00
--DESCRIPTION--
php refuses a path that contains a percent-encoded NUL with a ValueError
before it opens anything -- after the check for a real NUL byte and before
the options are looked at.
--FILE--
<?php
$calls = [
    'HTML' => fn(...$a) => Dom\HTMLDocument::createFromFile(...$a),
    'XML' => fn(...$a) => Dom\XMLDocument::createFromFile(...$a),
];
foreach ($calls as $name => $f) {
    foreach ([['a%00b'], ['%00'], ["x\0%00"], ['%00', -1]] as $args) {
        try {
            $f(...$args);
            echo "$name: no refusal\n";
        } catch (ValueError $e) {
            echo "$name ", json_encode($args), ": ", $e->getMessage(), "\n";
        }
    }
}

--EXPECT--
HTML ["a%00b"]: Dom\HTMLDocument::createFromFile(): Argument #1 ($path) must not contain percent-encoded NUL bytes
HTML ["%00"]: Dom\HTMLDocument::createFromFile(): Argument #1 ($path) must not contain percent-encoded NUL bytes
HTML ["x\u0000%00"]: Dom\HTMLDocument::createFromFile(): Argument #1 ($path) must not contain any null bytes
HTML ["%00",-1]: Dom\HTMLDocument::createFromFile(): Argument #1 ($path) must not contain percent-encoded NUL bytes
XML ["a%00b"]: Dom\XMLDocument::createFromFile(): Argument #1 ($path) must not contain percent-encoded NUL bytes
XML ["%00"]: Dom\XMLDocument::createFromFile(): Argument #1 ($path) must not contain percent-encoded NUL bytes
XML ["x\u0000%00"]: Dom\XMLDocument::createFromFile(): Argument #1 ($path) must not contain any null bytes
XML ["%00",-1]: Dom\XMLDocument::createFromFile(): Argument #1 ($path) must not contain percent-encoded NUL bytes
