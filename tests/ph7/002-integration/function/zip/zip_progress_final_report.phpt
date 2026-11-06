--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ZipArchive's progress callback is asked once more when the write is done
--EXTENSIONS--
zip
--FILE--
<?php
$file = __DIR__ . '/zip_progress_final.zip';
foreach ([1, 2, 3, 6] as $count) {
    foreach ([0.5, 0.1] as $rate) {
        @unlink($file);
        $zip = new ZipArchive();
        $zip->open($file, ZipArchive::CREATE);
        $seen = [];
        $zip->registerProgressCallback($rate, function ($r) use (&$seen) { $seen[] = round($r, 3); });
        for ($i = 0; $i < $count; $i++) {
            $zip->addFromString("e$i.txt", str_repeat('x', $i + 1));
        }
        $zip->close();
        echo "$count entries, rate $rate: ", implode(' ', $seen), "\n";
    }
}
@unlink($file);
?>
--CLEAN--
<?php @unlink(__DIR__ . "/zip_progress_final.zip"); ?>
--EXPECT--
1 entries, rate 0.5: 0 1
1 entries, rate 0.1: 0 1
2 entries, rate 0.5: 0 1
2 entries, rate 0.1: 0 0.5 1
3 entries, rate 0.5: 0 0.667
3 entries, rate 0.1: 0 0.333 0.667 1
6 entries, rate 0.5: 0 0.667
6 entries, rate 0.1: 0 0.167 0.333 0.5 0.667 0.833 1
