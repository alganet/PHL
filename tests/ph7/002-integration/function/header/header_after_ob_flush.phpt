--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
header() after an output buffer was flushed out is refused
--DESCRIPTION--
Output ob_start() holds does not send the headers, but flushing it out to
the real output does: a header() after ob_end_flush() or ob_flush() is
refused, and headers_sent() names the line of the flush. A buffer that is
discarded, or flushed out empty, sends nothing.
--FILE--
<?php
$log = [];
set_error_handler(function ($no, $msg) use (&$log) { $log[] = preg_replace('~at \S*:~', 'at line ', $msg); return true; });
ob_start();
ob_end_flush();
ob_start();
echo "held\n";
ob_end_clean();
$log[] = 'after a discarded buffer: ' . var_export(headers_sent(), true);
ob_start();
echo "out\n";
header("X-A: 1");
$log[] = 'inside a buffer: ' . var_export(headers_sent(), true);
ob_end_flush();
$log[] = 'after the flush: ' . var_export(headers_sent($file, $line), true) . ' line ' . $line;
header("X-B: 2");
echo implode("\n", $log), "\n";
?>
--EXPECT--
out
after a discarded buffer: false
inside a buffer: false
after the flush: true line 14
Cannot modify header information - headers already sent by (output started at line 14)
