--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ArrayObject::getIterator(): the iterator is made without its constructor and starts with the ArrayObject's flags
--FILE--
<?php
/* php makes the iterator object directly (spl_array_object_new_ex): no
 * constructor runs, not even a user subclass's, and the iterator takes the
 * ArrayObject's flags at that moment -- later setFlags() calls on either are
 * their own. This engine called the class's constructor with the store and
 * left the flags at 0. */
class AgiIterator extends ArrayIterator {
    public $agiTag = 'made directly';
    public function __construct(array|object $array = [], int $flags = 0) {
        echo "constructor ran\n";
        $this->agiTag = 'constructed';
        parent::__construct($array, $flags);
    }
}
foreach ([0, ArrayObject::STD_PROP_LIST, ArrayObject::ARRAY_AS_PROPS, 3] as $agiFlags) {
    $agiAo = new ArrayObject(['k' => 'v'], $agiFlags, 'AgiIterator');
    $agiIt = $agiAo->getIterator();
    echo get_class($agiIt), ' flags=', $agiIt->getFlags(), ' ', $agiIt->agiTag, ' ', json_encode($agiIt->getArrayCopy()), "\n";
}
$agiAo = new ArrayObject([1], ArrayObject::ARRAY_AS_PROPS);
$agiIt = $agiAo->getIterator();
$agiAo->setFlags(0);
echo $agiIt->getFlags(), ' ', $agiAo->getFlags(), "\n";
?>
--EXPECT--
AgiIterator flags=0 made directly {"k":"v"}
AgiIterator flags=1 made directly {"k":"v"}
AgiIterator flags=2 made directly {"k":"v"}
AgiIterator flags=3 made directly {"k":"v"}
2 0
