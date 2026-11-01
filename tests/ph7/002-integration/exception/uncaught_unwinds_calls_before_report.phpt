--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An uncaught exception unwinds every call before it is reported
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Noisy {
    public function __construct(public $name) {}
    public function __destruct() {
        echo "destruct {$this->name}\n";
        if ($this->name === "loud") {
            throw new LogicException("from {$this->name}");
        }
    }
}
function steps() {
    try {
        yield 1;
        yield 2;
    } finally {
        echo "generator finally\n";
    }
}
function work() {
    $quiet = new Noisy("quiet");
    $loud = new Noisy("loud");
    foreach (steps() as $i) {
        echo "step $i\n";
        throw new RuntimeException("stop");
    }
}
$global = new Noisy("global");
work();
--EXPECTF--
step 1
generator finally
destruct quiet
destruct loud

Fatal error: Uncaught RuntimeException: stop in %s:24
Stack trace:
#0 %s(28): work()
#1 {main}

Next LogicException: from loud in %s:7
Stack trace:
#0 %s(28): Noisy->__destruct()
#1 {main}
  thrown in %s on line 7
destruct global
