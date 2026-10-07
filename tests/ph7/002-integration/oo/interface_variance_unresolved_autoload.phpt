--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An interface's unresolved restatement is settled by what the autoloader supplies
--DESCRIPTION--
Where the declaration runs, a narrower class the autoloader declares settles
the pair and the interface is declared; an unrelated one is refused with the
ordinary compatibility fatal -- also through a parent past the first.
--FILE--
<?php
spl_autoload_register(function ($c) {
    echo "load $c\n";
    if ($c === 'IvAlNarrow') {
        eval('class IvAlNarrow extends IvAlBase {}');
    } elseif ($c === 'IvAlStranger') {
        eval('class IvAlStranger {}');
    }
});
class IvAlBase {}
interface IvAlParent {
    function f(): IvAlBase;
}
echo "before\n";
interface IvAlKid extends IvAlParent {
    function f(): IvAlNarrow;
}
var_dump(interface_exists('IvAlKid', false));
interface IvAlOther {}
interface IvAlBad extends IvAlOther, IvAlParent {
    function f(): IvAlStranger;
}
echo "unreached\n";
?>
--EXPECTF--
before
load IvAlNarrow
bool(true)
load IvAlStranger
%s Fatal error:  Declaration of IvAlBad::f(): IvAlStranger must be compatible with IvAlParent::f(): IvAlBase in %s on line 21%A
