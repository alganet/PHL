--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionExtension::getDependencies() for phar, SimpleXML, zip and standard
--FILE--
<?php
// php's modules declare what they need. PHL reports the dependencies on the
// modules it has (no apc or bz2 here), in php's order. (dom and uri also name
// php 8.5's lexbor module, which no PHL build has: left out.)
foreach (['Phar', 'SimpleXML', 'zip', 'standard', 'session', 'xml', 'PDO', 'pdo_sqlite', 'libxml', 'SPL', 'mbstring', 'xmlwriter', 'date'] as $e) {
    $d = array_filter((new ReflectionExtension($e))->getDependencies(), 'extension_loaded', ARRAY_FILTER_USE_KEY);
    echo $e, ' ', json_encode($d), "\n";
}
--EXPECT--
Phar {"openssl":"Optional","zlib":"Optional","standard":"Optional","hash":"Required","spl":"Required"}
SimpleXML {"libxml":"Required","spl":"Required"}
zip {"pcre":"Required"}
standard {"uri":"Required","session":"Optional"}
session {"spl":"Optional"}
xml {"libxml":"Required"}
PDO {"spl":"Required"}
pdo_sqlite {"pdo":"Required"}
libxml {"standard":"Required"}
SPL {"json":"Required"}
mbstring {"pcre":"Required"}
xmlwriter {"libxml":"Required"}
date []
