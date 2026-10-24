--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A memory_limit below what is already in use, or above max_memory_limit, given at startup is php's startup warning and the script still runs
--FILE--
<?php
$script = __DIR__ . '/memory_limit_refused_at_startup.php.tmp';
file_put_contents($script, '<?php echo "ran, memory_limit ", ini_get("memory_limit") === "8K" ? "is the refused 8K" : "is not 8K", " and ", ini_get("memory_limit") === "1G" ? "is 1G" : "is not 1G", "\n";');
foreach (['-d memory_limit=8K', '-d memory_limit=1G -d max_memory_limit=256M'] as $opts) {
    $out = [];
    exec(escapeshellarg(PHP_BINARY) . ' ' . $opts . ' ' . escapeshellarg($script) . ' 2>&1', $out, $rc);
    $ran = preg_grep('/^ran,/', $out);
    $warned = preg_grep('/Failed to set memory/', $out);
    echo $opts, ': exit ', $rc, ', ', implode('', $ran) ?: 'did not run', ', warned ', count($warned), "\n";
}
@unlink($script);
--EXPECT--
-d memory_limit=8K: exit 0, ran, memory_limit is not 8K and is not 1G, warned 1
-d memory_limit=1G -d max_memory_limit=256M: exit 0, ran, memory_limit is not 8K and is not 1G, warned 1
