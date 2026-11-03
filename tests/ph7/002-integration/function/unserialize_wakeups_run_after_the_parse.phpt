--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() runs every __wakeup()/__unserialize() after the whole payload is read, in completion order
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
/* php queues each object's __wakeup() or __unserialize() as the object is
 * completed (an inner one before the one holding it) and runs the queue only
 * once the whole payload has been read -- after the "Extra data" or "Error at
 * offset" warning, and even when the parse failed. The first call that throws
 * ends the queue, and the exception leaves unserialize() after that. An
 * autoloader that throws ends the parse itself, and nothing is woken. This
 * engine called each one the moment its object was complete. */
class UwrNode {
    public $n;
    public $child;
    public function __wakeup() {
        echo "  __wakeup({$this->n}), child ", is_object($this->child) ? $this->child->n : 'none', "\n";
        if ($this->n === 'boom') {
            throw new Exception('boom');
        }
    }
}
class UwrPayload {
    public $n;
    public function __serialize(): array { return ['n' => $this->n]; }
    public function __unserialize(array $data): void { $this->n = $data['n']; echo "  __unserialize({$this->n})\n"; }
}
function uwr_node(string $n, ?UwrNode $child = null): UwrNode {
    $o = new UwrNode;
    $o->n = $n;
    $o->child = $child;
    return $o;
}
$uwrP = new UwrPayload;
$uwrP->n = 'p';
$uwrS = serialize([uwr_node('outer', uwr_node('inner')), $uwrP, uwr_node('last')]);
echo "whole payload:\n";
unserialize($uwrS);
echo "extra data:\n";
unserialize($uwrS . 'zz');
echo "failed parse:\n";
var_dump(unserialize(substr($uwrS, 0, -1)));
echo "a wakeup that throws:\n";
try {
    unserialize(serialize([uwr_node('a'), uwr_node('boom'), uwr_node('c'), $uwrP]));
} catch (Exception $uwrErr) {
    echo "caught ", $uwrErr->getMessage(), "\n";
}
echo "an autoloader that throws:\n";
spl_autoload_register(function ($c) { throw new Exception("no $c"); });
try {
    unserialize('a:2:{i:0;O:7:"UwrNode":1:{s:1:"n";s:1:"x";}i:1;O:7:"Missing":0:{}}');
} catch (Exception $uwrErr) {
    echo "caught ", $uwrErr->getMessage(), "\n";
}
?>
--EXPECTF--
whole payload:
  __wakeup(inner), child none
  __wakeup(outer), child inner
  __unserialize(p)
  __wakeup(last), child none
extra data:

Warning: unserialize(): Extra data starting at offset 209 of 211 bytes in %s on line 36
  __wakeup(inner), child none
  __wakeup(outer), child inner
  __unserialize(p)
  __wakeup(last), child none
failed parse:

Warning: unserialize(): Error at offset 208 of 208 bytes in %s on line 38
  __wakeup(inner), child none
  __wakeup(outer), child inner
  __unserialize(p)
  __wakeup(last), child none
bool(false)
a wakeup that throws:
  __wakeup(a), child none
  __wakeup(boom), child none
caught boom
an autoloader that throws:
caught no Missing
