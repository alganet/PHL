--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
??= into a node list returned by a call is refused with an Error a catch takes
--SKIPIF--
<?php if (!extension_loaded('dom')) echo 'skip dom extension not available';
--FILE--
<?php
$dom = new DOMDocument;
$dom->loadXML('<a><b/></a>');
function nodes() { global $dom; return $dom->getElementsByTagName('missing'); }
try {
    nodes()[0] ??= 1;
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
try {
    $dom->getElementsByTagName('missing')[0] ??= 'x';
} catch (Error $e) {
    echo get_class($e), ": ", $e->getMessage(), "\n";
}
echo "done\n";
--EXPECT--
Error: Cannot use object of type DOMNodeList as array
Error: Cannot use object of type DOMNodeList as array
done
