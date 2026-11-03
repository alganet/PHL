--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An encoding that is no literal is a CompileError that eval() lets a catch take
--FILE--
<?php
foreach (['declare(encoding = $y);', 'declare(a = 1, encoding = 1 + 1); echo "never\n";', "\n\ndeclare(encoding = [])\n{ }"] as $src) {
    try {
        eval($src);
        echo "ran\n";
    } catch (CompileError $e) {
        echo get_class($e), ": ", $e->getMessage(), " (line ", $e->getLine(), ")\n";
    }
}
echo "after\n";
--EXPECT--
CompileError: Encoding must be a literal (line 1)
CompileError: Encoding must be a literal (line 1)
CompileError: Encoding must be a literal (line 3)
after
