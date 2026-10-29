--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A goto finds its label in a later PHP block of the same file
--FILE--
<?php
goto a;
echo "skipped\n";
?>
text after the first block
<?php
a:
echo "at a\n";
if (!isset($n)) { $n = 1; ?>
again
<?php goto a; }
eval('goto q; ?>skipped<?php q: echo "eval\n";');
?>
--EXPECT--
at a
again
at a
eval
