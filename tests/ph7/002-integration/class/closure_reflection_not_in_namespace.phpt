--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure is in no namespace for ReflectionFunction
--FILE--
<?php
namespace App\Tools;

function helper() {}

class Builder {
    public function make() {
        return function () {};
    }
}

foreach ([(new Builder())->make(), fn() => 1, helper(...)] as $callable) {
    $r = new \ReflectionFunction($callable);
    var_dump($r->inNamespace(), $r->getNamespaceName(), str_replace(__FILE__, "FILE", $r->getShortName()));
}
--EXPECT--
bool(false)
string(0) ""
string(37) "{closure:App\Tools\Builder::make():8}"
bool(false)
string(0) ""
string(17) "{closure:FILE:12}"
bool(true)
string(9) "App\Tools"
string(6) "helper"
