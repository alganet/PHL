--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
libxml_set_external_entity_loader() resolves the DTD a validation loads
--EXTENSIONS--
dom
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$xml = '<!DOCTYPE memo PUBLIC "-//EX//MEMO" "http://example.invalid/memo.dtd"><memo>hi</memo>';
$dtd = '<!ELEMENT memo (#PCDATA)>';
function memo(string $xml): DOMDocument {
    $doc = new DOMDocument();
    $doc->loadXML($xml);
    return $doc;
}

// a stream answer is the entity's content
libxml_set_external_entity_loader(function ($public, $system, $context) use ($dtd) {
    echo "asked for $public at $system\n";
    var_dump(array_keys($context));
    $stream = fopen('php://memory', 'w+');
    fwrite($stream, $dtd);
    rewind($stream);
    return $stream;
});
var_dump(memo($xml)->validate());

// a string answer is a path libxml opens itself
$file = tempnam(sys_get_temp_dir(), 'dtd');
file_put_contents($file, '<!ELEMENT memo (#PCDATA)>');
libxml_set_external_entity_loader(fn($public, $system) => $file);
var_dump(memo($xml)->validate());
unlink($file);

// null is php's own failure
libxml_set_external_entity_loader(fn() => null);
var_dump(memo($xml)->validate());

// a resolver that throws: the exception, and nothing more is reported
libxml_set_external_entity_loader(function () {
    throw new RuntimeException('no catalog');
});
try {
    memo($xml)->validate();
} catch (RuntimeException $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
libxml_set_external_entity_loader(null);
var_dump(libxml_get_external_entity_loader());
?>
--EXPECTF--
asked for -//EX//MEMO at http://example.invalid/memo.dtd
array(4) {
  [0]=>
  string(9) "directory"
  [1]=>
  string(10) "intSubName"
  [2]=>
  string(9) "extSubURI"
  [3]=>
  string(12) "extSubSystem"
}
bool(true)
bool(true)

Warning: DOMDocument::validate(): Failed to load external entity "-//EX//MEMO" in %s on line 30

Warning: DOMDocument::validate(): Could not load the external subset "http://example.invalid/memo.dtd" in %s on line 30
bool(false)
RuntimeException: no catalog
NULL
