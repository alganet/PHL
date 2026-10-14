--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A use statement in the global namespace naming no namespace warns that it has no effect
--FILE--
<?php
use A, B\C, \D;
use function f;
use const K;
use E as F;
use G\{H};
echo "ran\n";
?>
--EXPECTF--
%AWarning:%AThe use statement with non-compound name 'A' has no effect in %s on line 2
%AWarning:%AThe use statement with non-compound name 'D' has no effect in %s on line 2
%AWarning:%AThe use statement with non-compound name 'f' has no effect in %s on line 3
%AWarning:%AThe use statement with non-compound name 'K' has no effect in %s on line 4
%Aran
