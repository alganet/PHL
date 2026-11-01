--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A parenthesised Foo::class before a call is the class name, not a method named class
--FILE--
<?php
namespace App;

class Widget {
    public function __construct(public string $label = 'none') {}
    public static function class() { return 'the method named class'; }
}
function Widget() { return 'the function'; }

$made = new (Widget::class)('made');
echo get_class($made), ' ', $made->label, "\n";
echo Widget::class(), "\n";
try {
    echo (Widget::class)(), "\n";
} catch (\Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
?>
--EXPECT--
App\Widget made
the method named class
the function
