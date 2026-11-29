--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMDocument and SimpleXML file loads warn on a path spelling %00
--DESCRIPTION--
php's libxml file opener refuses a path containing a percent-encoded NUL
before it stats or opens anything: "URI must not contain percent-encoded
NUL bytes", then libxml's own report of the load it could not make, and
the loader answers false.
--FILE--
<?php
$calls = [
    'DOMDocument::load' => fn($p) => (new DOMDocument)->load($p),
    'DOMDocument::loadHTMLFile' => fn($p) => (new DOMDocument)->loadHTMLFile($p),
    'simplexml_load_file' => fn($p) => simplexml_load_file($p),
];
// libxml 2.13 reworded its loader's warning ("failed to load external entity
// \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
set_error_handler(function ($no, $str) { echo "  warning: ", preg_replace('~load "[^"]*[/\\\\]([^/\\\\"]+)"~', 'load ".../$1"', preg_replace('/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', 'failed to load $1', $str)), "\n"; return true; });
foreach ($calls as $name => $f) {
    foreach (['a%00b', 'x%00'] as $p) {
        echo "$name($p): ", var_export($f($p), true), "\n";
    }
}

--EXPECT--
DOMDocument::load(a%00b):   warning: DOMDocument::load(): URI must not contain percent-encoded NUL bytes
  warning: DOMDocument::load(): I/O warning : failed to load ".../a%00b"
false
DOMDocument::load(x%00):   warning: DOMDocument::load(): URI must not contain percent-encoded NUL bytes
  warning: DOMDocument::load(): I/O warning : failed to load ".../x%00"
false
DOMDocument::loadHTMLFile(a%00b):   warning: DOMDocument::loadHTMLFile(): URI must not contain percent-encoded NUL bytes
  warning: DOMDocument::loadHTMLFile(): I/O warning : failed to load "a%00b"
false
DOMDocument::loadHTMLFile(x%00):   warning: DOMDocument::loadHTMLFile(): URI must not contain percent-encoded NUL bytes
  warning: DOMDocument::loadHTMLFile(): I/O warning : failed to load "x%00"
false
simplexml_load_file(a%00b):   warning: simplexml_load_file(): URI must not contain percent-encoded NUL bytes
  warning: simplexml_load_file(): I/O warning : failed to load "a%00b"
false
simplexml_load_file(x%00):   warning: simplexml_load_file(): URI must not contain percent-encoded NUL bytes
  warning: simplexml_load_file(): I/O warning : failed to load "x%00"
false
