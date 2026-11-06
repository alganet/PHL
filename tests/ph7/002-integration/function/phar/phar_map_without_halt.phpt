--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Phar::mapPhar() in a file with no __HALT_COMPILER() refuses before reading the file
--EXTENSIONS--
phar
--FILE--
<?php
foreach (['x', null] as $alias) {
    try {
        var_dump(Phar::mapPhar($alias));
    } catch (PharException $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
echo "done\n";
--EXPECT--
PharException: __HALT_COMPILER(); must be declared in a phar
PharException: __HALT_COMPILER(); must be declared in a phar
done
