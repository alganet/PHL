--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getExternalAttributes*() with FL_UNCHANGED reads the attributes the archive holds on disk
--EXTENSIONS--
zip
--FILE--
<?php
$file = __DIR__ . '/zip_ext_attr_unchanged.zip';
@unlink($file);
$zip = new ZipArchive();
$zip->open($file, ZipArchive::CREATE);
$zip->addFromString('kept.txt', 'k');
$zip->setExternalAttributesName('kept.txt', ZipArchive::OPSYS_UNIX, 0644 << 16);
$zip->close();

$zip->open($file);
$zip->setExternalAttributesName('kept.txt', ZipArchive::OPSYS_DOS, 32);
$zip->addFromString('fresh.txt', 'f');
foreach ([0, ZipArchive::FL_UNCHANGED] as $flags) {
    foreach (['kept.txt', 'fresh.txt'] as $name) {
        $opsys = $attr = 'untouched';
        $ok = $zip->getExternalAttributesName($name, $opsys, $attr, $flags);
        printf("%s flags=%d: %s opsys=%s attr=%s status=%d\n", $name, $flags,
            var_export($ok, true), var_export($opsys, true), var_export($attr, true), $zip->status);
    }
}
var_dump($zip->getExternalAttributesIndex(0, $o, $a, ZipArchive::FL_UNCHANGED), $o, $a);
$zip->close();
@unlink($file);
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_ext_attr_unchanged.zip"); ?>
--EXPECT--
kept.txt flags=0: true opsys=0 attr=32 status=0
fresh.txt flags=0: true opsys=3 attr=2176188416 status=0
kept.txt flags=8: true opsys=3 attr=27525120 status=0
fresh.txt flags=8: false opsys='untouched' attr='untouched' status=18
bool(true)
int(3)
int(27525120)
