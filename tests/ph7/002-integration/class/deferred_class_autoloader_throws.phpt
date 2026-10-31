--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A class declaration whose autoloaded requirement threw lands that exception
--FILE--
<?php
spl_autoload_register(function ($name) {
    echo "load $name\n";
    if ($name === 'Foo') {
        class Foo implements Bar {}
    } else {
        throw new Exception("no $name");
    }
});

function declare_it() {
    class Baz extends Missing {}
}

for ($i = 1; $i <= 2; $i++) {
    try {
        new Foo;
    } catch (Throwable $e) {
        echo "$i: ", get_class($e), ': ', $e->getMessage(), "\n";
    }
}
for ($i = 1; $i <= 2; $i++) {
    try {
        declare_it();
    } catch (Throwable $e) {
        echo "$i: ", get_class($e), ': ', $e->getMessage(), "\n";
    }
}
var_dump(class_exists('Foo', false), class_exists('Baz', false));
echo "done\n";
?>
--EXPECT--
load Foo
load Bar
1: Exception: no Bar
load Foo
load Bar
2: Exception: no Bar
load Missing
1: Exception: no Missing
load Missing
2: Exception: no Missing
bool(false)
bool(false)
done
