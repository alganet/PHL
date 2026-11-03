--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
serialize() and __sleep(): a property named twice is written once with a warning, and a mangled name finds the property it spells
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php collects __sleep()'s names into a table keyed by the property, so a
 * second name for one property warns `"x" is returned from __sleep() multiple
 * times` and adds nothing. It looks each name up in the property table, where a
 * private is stored as "\0Class\0name" and a protected one as "\0*\0name" --
 * so those spellings find the property when the visibility (and the declaring
 * class) agree. Both warnings print the name as a C string: up to its first
 * NUL. This engine wrote a repeated property twice and refused every mangled
 * name. */
class SdmParent {
    private $pp = 'parent private';
    protected $pr = 'protected';
    public $pu = 'public';
}
class SdmChild extends SdmParent {
    private $cp = 'child private';
    public $b = 1;
    public $c = 2;
    public function __construct(public $sdmCase = 0) {}
    public function __sleep() {
        return match ($this->sdmCase) {
            0 => ['b', 'c', 'b'],
            1 => ['b', 'b', 'b'],
            2 => ['cp', "\0SdmChild\0cp"],
            3 => ['pr', "\0*\0pr", 'pr'],
            4 => ['nope', 'nope'],
            5 => ["\0SdmParent\0pp", 'cp'],
            6 => ['pp'],
            7 => ["\0SdmChild\0pp", "\0*\0pu", "\0SdmParent\0pr"],
        };
    }
}
for ($sdmI = 0; $sdmI <= 7; $sdmI++) {
    echo $sdmI, ': ', str_replace("\0", '~', serialize(new SdmChild($sdmI))), "\n";
}
?>
--EXPECTF--
0: 
Warning: serialize(): "b" is returned from __sleep() multiple times in %s on line 34
O:8:"SdmChild":2:{s:1:"b";i:1;s:1:"c";i:2;}
1: 
Warning: serialize(): "b" is returned from __sleep() multiple times in %s on line 34

Warning: serialize(): "b" is returned from __sleep() multiple times in %s on line 34
O:8:"SdmChild":1:{s:1:"b";i:1;}
2: 
Warning: serialize(): "" is returned from __sleep() multiple times in %s on line 34
O:8:"SdmChild":1:{s:12:"~SdmChild~cp";s:13:"child private";}
3: 
Warning: serialize(): "" is returned from __sleep() multiple times in %s on line 34

Warning: serialize(): "pr" is returned from __sleep() multiple times in %s on line 34
O:8:"SdmChild":1:{s:5:"~*~pr";s:9:"protected";}
4: 
Warning: serialize(): "nope" returned as member variable from __sleep() but does not exist in %s on line 34

Warning: serialize(): "nope" returned as member variable from __sleep() but does not exist in %s on line 34
O:8:"SdmChild":0:{}
5: O:8:"SdmChild":2:{s:13:"~SdmParent~pp";s:14:"parent private";s:12:"~SdmChild~cp";s:13:"child private";}
6: 
Warning: serialize(): "pp" returned as member variable from __sleep() but does not exist in %s on line 34
O:8:"SdmChild":0:{}
7: 
Warning: serialize(): "" returned as member variable from __sleep() but does not exist in %s on line 34

Warning: serialize(): "" returned as member variable from __sleep() but does not exist in %s on line 34

Warning: serialize(): "" returned as member variable from __sleep() but does not exist in %s on line 34
O:8:"SdmChild":0:{}
