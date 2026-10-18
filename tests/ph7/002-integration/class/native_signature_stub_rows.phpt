--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The Dom documents and PharFileInfo declare the return types php's stubs do
--SKIPIF--
<?php if (!extension_loaded("dom") || !extension_loaded("phar")) echo "skip needs ext/dom and ext/phar"; ?>
--FILE--
<?php
// Native method signatures as php's stubs declare them: the Dom documents'
// writers with a plain (not tentative) return type, and PharFileInfo's
// three `true` tentative returns.
foreach (['Dom\XMLDocument' => ['saveXml', 'saveXmlFile'], 'Dom\HTMLDocument' => ['saveXml', 'saveXmlFile', 'saveHtmlFile'],
          'PharFileInfo' => ['compress', 'decompress', 'delMetadata']] as $c => $ms) {
    foreach ($ms as $m) {
        $r = new ReflectionMethod($c, $m);
        echo "$c::$m ", $r->hasReturnType() ? 'returns ' . $r->getReturnType() : 'tentative ' . $r->getTentativeReturnType(), "\n";
    }
}
--EXPECT--
Dom\XMLDocument::saveXml returns string|false
Dom\XMLDocument::saveXmlFile returns int|false
Dom\HTMLDocument::saveXml returns string|false
Dom\HTMLDocument::saveXmlFile returns int|false
Dom\HTMLDocument::saveHtmlFile returns int|false
PharFileInfo::compress tentative true
PharFileInfo::decompress tentative true
PharFileInfo::delMetadata tentative true
