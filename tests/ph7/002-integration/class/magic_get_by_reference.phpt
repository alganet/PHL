--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference __get hands out the variable it returned
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
class Bag {
    private $data = ['list' => [], 'n' => 1];
    public function &__get($name) {
        echo "get($name)\n";
        if (!array_key_exists($name, $this->data)) {
            $this->data[$name] = null;
        }
        return $this->data[$name];
    }
    public function json() { return json_encode($this->data); }
}
function append(&$list) { $list[] = 'by-ref arg'; }

$b = new Bag;
$b->list[] = 'pushed';
$b->list['k'] = 'keyed';
$b->fresh['a']['b'] = 1;
$r = &$b->n;
$r = 42;
append($b->list);
foreach ($b->list as &$item) {
    $item = strtoupper($item);
}
unset($item);
echo $b->json(), "\n";

class ByValue {
    public function __get($name) { echo "value get($name)\n"; return []; }
}
$v = new ByValue;
$v->x[] = 1;

$proxy = (new ReflectionClass(Bag::class))->newLazyProxy(function () {
    echo "init\n";
    return new Bag;
});
$p = &$proxy->late;
echo "bound before init\n";
--EXPECTF--
get(list)
get(list)
get(fresh)
get(n)
get(list)
get(list)
{"list":{"0":"PUSHED","k":"KEYED","1":"BY-REF ARG"},"n":42,"fresh":{"a":{"b":1}}}
value get(x)

Notice: Indirect modification of overloaded property ByValue::$x has no effect in %s on line 32
get(late)
init
bound before init
