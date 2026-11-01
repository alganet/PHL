--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
clone() with updates runs a property's set hook and refuses a get-only virtual one
--FILE--
<?php
class Account {
    public string $owner = 'none' {
        set { echo "set owner\n"; $this->owner = ucfirst($value); }
    }
    public int $limit = 0 {
        set { echo "set limit\n"; if ($value > 100) throw new RangeException('too high'); $this->limit = $value; }
    }
    public string $label { get => "acct:" . $this->owner; }
}
class Savings extends Account {}

$a = new Account;
$a = new Account;
var_dump(clone($a, ['owner' => 'ana', 'limit' => 50]));
try { clone($a, ['limit' => 500, 'owner' => 'bob']); } catch (RangeException $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
try { clone($a, ['label' => 'x']); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }

--EXPECT--
set owner
set limit
object(Account)#1 (2) {
  ["owner"]=>
  string(3) "Ana"
  ["limit"]=>
  int(50)
}
set limit
RangeException: too high
Error: Property Account::$label is read-only
