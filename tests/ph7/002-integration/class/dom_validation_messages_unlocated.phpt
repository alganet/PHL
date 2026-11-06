--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Schema and RelaxNG validation report libxml's messages without a location suffix
--EXTENSIONS--
dom
--FILE--
<?php
$messages = [];
set_error_handler(function (int $no, string $msg) use (&$messages) {
    $messages[] = $msg;
    return true;
});
function report(string $label, bool $ok, array &$messages): void {
    $located = 0;
    foreach ($messages as $m) {
        if (str_contains($m, ', line: ') || str_contains($m, ' in Entity')) {
            $located++;
        }
    }
    echo $label, ': ', $ok ? 'valid' : 'invalid',
        ', ', count($messages) > 0 ? 'reported' : 'silent',
        ', ', $located, " with a location\n";
    $messages = [];
}

$doc = new DOMDocument();
$doc->loadXML('<basket><apple/><pear/></basket>');

$xsd = '<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema">'
    . '<xs:element name="basket"><xs:complexType><xs:sequence>'
    . '<xs:element name="apple" maxOccurs="unbounded"/>'
    . '</xs:sequence></xs:complexType></xs:element></xs:schema>';
report('schema', $doc->schemaValidateSource($xsd), $messages);

$rng = '<element name="basket" xmlns="http://relaxng.org/ns/structure/1.0">'
    . '<oneOrMore><element name="apple"><empty/></element></oneOrMore></element>';
report('relaxng', $doc->relaxNGValidateSource($rng), $messages);

report('broken schema', $doc->schemaValidateSource('not a schema'), $messages);

// a valid document says nothing
$good = new DOMDocument();
$good->loadXML('<basket><apple/></basket>');
report('schema, valid', $good->schemaValidateSource($xsd), $messages);
?>
--EXPECT--
schema: invalid, reported, 0 with a location
relaxng: invalid, reported, 0 with a location
broken schema: invalid, reported, 0 with a location
schema, valid: valid, silent, 0 with a location
