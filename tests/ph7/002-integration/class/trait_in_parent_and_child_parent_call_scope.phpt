--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parent:: reaching a trait method the parent composed runs it as the parent's
--FILE--
<?php
trait Greets {
    public function hello() {
        echo __CLASS__, "\n";
        if (method_exists(get_parent_class(self::class) ?: '', 'hello')) {
            parent::hello();
        }
    }
    public static function about() {
        return __CLASS__ . ' self=' . self::LEVEL . ' static=' . static::class;
    }
    public function chain() {
        return self::about();
    }
}

class Base { const LEVEL = 'base'; use Greets; }
class Middle extends Base { const LEVEL = 'middle'; use Greets; }
class Leaf extends Middle {
    const LEVEL = 'leaf';
    use Greets;
    public function fromParent() { return parent::about(); }
    public function chainFromParent() { return parent::chain(); }
}

(new Leaf)->hello();
echo Leaf::about(), "\n";
echo (new Leaf)->fromParent(), "\n";
echo (new Leaf)->chainFromParent(), "\n";
?>
--EXPECT--
Leaf
Middle
Base
Leaf self=leaf static=Leaf
Middle self=middle static=Leaf
Middle self=middle static=Leaf
