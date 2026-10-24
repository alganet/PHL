--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SplDoublyLinkedList::__unserialize() pushes the stored values onto the list and requires all three slots
--FILE--
<?php
function spl_dm_try($spl_dm_d) {
    $spl_dm_l = new SplDoublyLinkedList;
    $spl_dm_l->push('p');
    try {
        $spl_dm_l->__unserialize($spl_dm_d);
    } catch (Throwable $spl_dm_e) {
        echo get_class($spl_dm_e), ": ", $spl_dm_e->getMessage(), " | ";
    }
    echo count($spl_dm_l), " ", $spl_dm_l->getIteratorMode(), " ";
    foreach ($spl_dm_l as $spl_dm_k => $spl_dm_v) echo "$spl_dm_k=", json_encode($spl_dm_v), " ";
    echo "\n";
}
spl_dm_try([2, ['a', 'b'], []]);
spl_dm_try([0, [5 => 'a', 'k' => 'b'], []]);
spl_dm_try([0, ['a']]);
spl_dm_try([0, ['a'], 'x']);
spl_dm_try([0, 'x', []]);
spl_dm_try(['0', ['a'], []]);
spl_dm_try([1 => ['a'], 0 => 2, 2 => []]);
--EXPECT--
3 2 2="b" 1="a" 0="p" 
3 0 0="p" 1="a" 2="b" 
UnexpectedValueException: Incomplete or ill-typed serialization data | 1 0 0="p" 
UnexpectedValueException: Incomplete or ill-typed serialization data | 1 0 0="p" 
UnexpectedValueException: Incomplete or ill-typed serialization data | 1 0 0="p" 
UnexpectedValueException: Incomplete or ill-typed serialization data | 1 0 0="p" 
2 2 1="a" 0="p" 
