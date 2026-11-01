--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch binding into a reference a typed property holds is held to the property's type
--FILE--
<?php
class Holder {
    public int $count = 7;
    public ?Throwable $last = null;
    public string $label = "none";
}
function capture(Holder $h, string $prop): void {
    $slot = &$h->$prop;
    try {
        try {
            throw new RuntimeException("boom");
        } catch (RuntimeException $slot) {
            echo "caught into $prop\n";
        }
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
$h = new Holder;
capture($h, 'count');
capture($h, 'last');
capture($h, 'label');
var_dump($h->count, get_class($h->last), $h->label);
--EXPECT--
Cannot assign RuntimeException to reference held by property Holder::$count of type int
caught into last
Cannot assign RuntimeException to reference held by property Holder::$label of type string
int(7)
string(16) "RuntimeException"
string(4) "none"
