--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Exception's constructor writes and its getters read through a subclass's property hooks
--FILE--
<?php
class E extends Exception {
    protected $code {
        set($v) {
            echo "set code $v\n";
            if ($v == 2) {
                throw new LogicException("refused $v");
            }
            $this->code = $v;
        }
    }
    protected $message {
        set($v) { echo "set message $v\n"; $this->message = strtoupper($v); }
        get => "[" . $this->message . "]";
    }
}
$e = new E("first", 1, new Exception("p1"));
var_dump($e->getMessage(), $e->getCode(), $e->getPrevious()->getMessage());
try {
    $e->__construct("second", 2, new Exception("p2"));
} catch (LogicException $x) {
    echo "caught: ", $x->getMessage(), "\n";
}
var_dump($e->getMessage(), $e->getCode(), $e->getPrevious()->getMessage());

class EE extends ErrorException {
    protected int $severity {
        set(int $s) { echo "set severity $s\n"; $this->severity = $s; }
    }
}
$ee = new EE("m", 0, E_WARNING);
var_dump($ee->getSeverity());
$ee->__construct("again");
var_dump($ee->getSeverity());

$plain = new ErrorException("a", 0, E_NOTICE);
$plain->__construct("b");
var_dump($plain->getSeverity());
?>
--EXPECT--
set message first
set code 1
string(7) "[FIRST]"
int(1)
string(2) "p1"
set message second
set code 2
caught: refused 2
string(8) "[SECOND]"
int(1)
string(2) "p1"
set severity 2
int(2)
set severity 1
int(1)
int(1)
