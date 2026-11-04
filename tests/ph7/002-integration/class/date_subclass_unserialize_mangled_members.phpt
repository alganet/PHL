--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Unserializing a date subclass restores its non-public members by scope
--FILE--
<?php
// Unserializing a date subclass writes the payload's non-public members back
// by their mangled names: a protected one is the object's own, a private one is
// written as the class it names sees it -- the object's class or an ancestor
// -- and a private one naming a class that does not exist is dropped.
class Base extends DateTimeImmutable {
    private $secret = 'base default';
    function secret() { return $this->secret; }
}
class Stamp extends Base {
    private $mine = 0;
    protected $shared;
    function __construct($t) { parent::__construct($t, new DateTimeZone('UTC')); $this->mine = 2; $this->shared = 4; }
    function dump() { return [$this->mine, $this->shared, $this->secret()]; }
}
class Zone extends DateTimeZone {
    private $label = 'none';
    protected $note;
    function dump() { return [$this->label, $this->note]; }
}
class Gap extends DateInterval {
    private $why = 'none';
    protected $who;
    function dump() { return [$this->why, $this->who]; }
}
$enc = fn($s) => str_replace('!', "\0", $s);
$u = unserialize(serialize(new Stamp('2023-03-09 17:03:11')));
echo json_encode($u->dump()), ' ', $u->format('Y-m-d H:i'), "\n";
$s = 'O:5:"Stamp":7:{s:4:"date";s:26:"2023-03-09 17:03:11.000000";s:13:"timezone_type";i:3;s:8:"timezone";s:3:"UTC";'
   . 's:11:"!Stamp!mine";i:7;s:9:"!*!shared";i:8;s:12:"!Base!secret";s:3:"set";s:10:"!Nope!mine";i:99;}';
$u = unserialize($enc($s));
echo json_encode($u->dump()), "\n";
$s = 'O:5:"Stamp":5:{s:4:"date";s:26:"2023-03-09 17:03:11.000000";s:13:"timezone_type";i:3;s:8:"timezone";s:3:"UTC";'
   . 's:10:"!Nope!mine";i:99;s:13:"!Ghost!secret";i:99;}';
$u = unserialize($enc($s));
echo json_encode($u->dump()), "\n";
$s = 'O:4:"Zone":4:{s:13:"timezone_type";i:3;s:8:"timezone";s:12:"Europe/Paris";s:11:"!Zone!label";s:2:"ok";s:7:"!*!note";i:5;}';
$u = unserialize($enc($s));
echo json_encode($u->dump()), ' ', $u->getName(), "\n";
$g = new Gap('P1D');
$s = str_replace([$enc('s:8:"!Gap!why";s:4:"none"'), $enc('s:6:"!*!who";N;')],
    [$enc('s:8:"!Gap!why";s:4:"test"'), $enc('s:6:"!*!who";i:6;')], serialize($g));
$u = unserialize($s);
echo json_encode($u->dump()), ' ', $u->d, "\n";
--EXPECT--
[2,4,"base default"] 2023-03-09 17:03
[7,8,"set"]
[0,null,"base default"]
["ok",5] Europe/Paris
["test",6] 1
