--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reflection reads a function name past one leading backslash
--FILE--
<?php
namespace Lib {
    function helper(int $count) {}
}
namespace {
    function plain(string $text) {}

    foreach (['\plain', 'plain', '\Lib\helper', '\strlen', '\\\\plain'] as $name) {
        try {
            $f = new ReflectionFunction($name);
            $p = new ReflectionParameter($name, 0);
            echo $name, ' => ', $f->getName(), '(', $p->getName(), ")\n";
        } catch (ReflectionException $e) {
            echo $name, ' => ', $e->getMessage(), "\n";
        }
    }
}
?>
--EXPECT--
\plain => plain(text)
plain => plain(text)
\Lib\helper => Lib\helper(count)
\strlen => strlen(string)
\\plain => Function \\plain() does not exist
