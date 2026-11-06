--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
finfo runs its text rows over UTF-16 and UTF-32 text decoded, but not the rows that test raw bytes; under UTF-32 only the type comes through
--SKIPIF--
<?php
/* a capability guard: CI's Windows php is built without ext/fileinfo */
if (!extension_loaded('fileinfo')) {
    die("skip this php has no ext/fileinfo\n");
}
--FILE--
<?php
// ASCII text spelled in the four BOM'd wide encodings
function wide(string $s, string $enc): string {
    $out = ['UTF-16LE' => "\xFF\xFE", 'UTF-16BE' => "\xFE\xFF", 'UTF-32LE' => "\xFF\xFE\0\0", 'UTF-32BE' => "\0\0\xFE\xFF"][$enc];
    foreach (str_split($s) as $c) {
        $out .= match ($enc) {
            'UTF-16LE' => $c . "\0",
            'UTF-16BE' => "\0" . $c,
            'UTF-32LE' => $c . "\0\0\0",
            'UTF-32BE' => "\0\0\0" . $c,
        };
    }
    return $out;
}
$texts = [
    'sh'   => "#!/bin/sh\necho hi\n",
    'xml'  => "<?xml version=\"1.0\"?>\n<root/>\n",
    'svg'  => "<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\"/>\n",
    'html' => "<!DOCTYPE html>\n<html></html>\n",
    'php'  => "<?php echo 1;\n",
    'diff' => "--- a\n+++ b\n@@ -1 +1 @@\n-x\n+y\n",
    'csv'  => "a,b,c\n1,2,3\n4,5,6\n",
    'mail' => "From: a@b\nTo: c@d\n\nhi\n",
    'json' => "{\"a\": 1}\n",
    'rtf'  => "{\\rtf1\\ansi hello}\n",
    'ps'   => "%!PS-Adobe-3.0\n%%EOF\n",
];
$d = new finfo();
$m = new finfo(FILEINFO_MIME);
foreach (['UTF-16LE', 'UTF-16BE', 'UTF-32LE', 'UTF-32BE'] as $enc) {
    foreach ($texts as $k => $s) {
        $b = wide($s, $enc);
        echo "$enc $k: ", $d->buffer($b), ' | ', $m->buffer($b), "\n";
    }
}
?>
--EXPECT--
UTF-16LE sh: POSIX shell script, Unicode text, UTF-16, little-endian text executable | text/x-shellscript; charset=utf-16le
UTF-16LE xml: XML 1.0 document, Unicode text, UTF-16, little-endian text | text/xml; charset=utf-16le
UTF-16LE svg: SVG Scalable Vector Graphics image, Unicode text, UTF-16, little-endian text | image/svg+xml; charset=utf-16le
UTF-16LE html: HTML document, Unicode text, UTF-16, little-endian text | text/html; charset=utf-16le
UTF-16LE php: PHP script, Unicode text, UTF-16, little-endian text | text/x-php; charset=utf-16le
UTF-16LE diff: unified diff output, Unicode text, UTF-16, little-endian text | text/x-diff; charset=utf-16le
UTF-16LE csv: CSV Unicode text, UTF-16, little-endian text | text/csv; charset=utf-16le
UTF-16LE mail: news or mail, Unicode text, UTF-16, little-endian text | message/rfc822; charset=utf-16le
UTF-16LE json: Unicode text, UTF-16, little-endian text | text/plain; charset=utf-16le
UTF-16LE rtf: Unicode text, UTF-16, little-endian text | text/plain; charset=utf-16le
UTF-16LE ps: Unicode text, UTF-16, little-endian text | text/plain; charset=utf-16le
UTF-16BE sh: POSIX shell script, Unicode text, UTF-16, big-endian text executable | text/x-shellscript; charset=utf-16be
UTF-16BE xml: XML 1.0 document, Unicode text, UTF-16, big-endian text | text/xml; charset=utf-16be
UTF-16BE svg: SVG Scalable Vector Graphics image, Unicode text, UTF-16, big-endian text | image/svg+xml; charset=utf-16be
UTF-16BE html: HTML document, Unicode text, UTF-16, big-endian text | text/html; charset=utf-16be
UTF-16BE php: PHP script, Unicode text, UTF-16, big-endian text | text/x-php; charset=utf-16be
UTF-16BE diff: unified diff output, Unicode text, UTF-16, big-endian text | text/x-diff; charset=utf-16be
UTF-16BE csv: CSV Unicode text, UTF-16, big-endian text | text/csv; charset=utf-16be
UTF-16BE mail: news or mail, Unicode text, UTF-16, big-endian text | message/rfc822; charset=utf-16be
UTF-16BE json: Unicode text, UTF-16, big-endian text | text/plain; charset=utf-16be
UTF-16BE rtf: Unicode text, UTF-16, big-endian text | text/plain; charset=utf-16be
UTF-16BE ps: Unicode text, UTF-16, big-endian text | text/plain; charset=utf-16be
UTF-32LE sh: Unicode text, UTF-32, little-endian | text/x-shellscript; charset=utf-32le
UTF-32LE xml: Unicode text, UTF-32, little-endian | text/xml; charset=utf-32le
UTF-32LE svg: Unicode text, UTF-32, little-endian | image/svg+xml; charset=utf-32le
UTF-32LE html: Unicode text, UTF-32, little-endian | text/html; charset=utf-32le
UTF-32LE php: Unicode text, UTF-32, little-endian | text/x-php; charset=utf-32le
UTF-32LE diff: Unicode text, UTF-32, little-endian | text/x-diff; charset=utf-32le
UTF-32LE csv: CSV Unicode text, UTF-32, little-endian text | text/csv; charset=utf-32le
UTF-32LE mail: Unicode text, UTF-32, little-endian | message/rfc822; charset=utf-32le
UTF-32LE json: Unicode text, UTF-32, little-endian | text/plain; charset=utf-32le
UTF-32LE rtf: Unicode text, UTF-32, little-endian | text/plain; charset=utf-32le
UTF-32LE ps: Unicode text, UTF-32, little-endian | text/plain; charset=utf-32le
UTF-32BE sh: Unicode text, UTF-32, big-endian | text/x-shellscript; charset=utf-32be
UTF-32BE xml: Unicode text, UTF-32, big-endian | text/xml; charset=utf-32be
UTF-32BE svg: Unicode text, UTF-32, big-endian | image/svg+xml; charset=utf-32be
UTF-32BE html: Unicode text, UTF-32, big-endian | text/html; charset=utf-32be
UTF-32BE php: Unicode text, UTF-32, big-endian | text/x-php; charset=utf-32be
UTF-32BE diff: Unicode text, UTF-32, big-endian | text/x-diff; charset=utf-32be
UTF-32BE csv: CSV Unicode text, UTF-32, big-endian text | text/csv; charset=utf-32be
UTF-32BE mail: Unicode text, UTF-32, big-endian | message/rfc822; charset=utf-32be
UTF-32BE json: Unicode text, UTF-32, big-endian | text/plain; charset=utf-32be
UTF-32BE rtf: Unicode text, UTF-32, big-endian | text/plain; charset=utf-32be
UTF-32BE ps: Unicode text, UTF-32, big-endian | text/plain; charset=utf-32be
