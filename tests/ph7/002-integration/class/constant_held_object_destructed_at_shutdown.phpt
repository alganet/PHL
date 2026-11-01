--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An object a constant holds is destructed at shutdown
--FILE--
<?php
class Held {
    public function __construct(public $n) {}
    public function __destruct() {
        echo "destruct {$this->n}\n";
        if ($this->n === 3) {
            throw new Exception("from {$this->n}");
        }
    }
}
set_exception_handler(function (Throwable $e) {
    echo "handler: ", $e->getMessage(), "\n";
});
const FIRST = new Held(1);
define('SECOND', new Held(2));
const THIRD = new Held(3);
const LIST_OF = [new Held(4)];
$local = new Held(5);
echo "end\n";
--EXPECT--
end
destruct 5
destruct 1
destruct 2
destruct 3
handler: from 3
destruct 4
