--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PDO's and ZipArchive's password parameters are #[SensitiveParameter]
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
// php's stubs declare the password parameters of PDO's constructor and connect()
// and of ZipArchive's three password setters #[\SensitiveParameter].
foreach ([['PDO', '__construct'], ['PDO', 'connect'], ['Pdo\Sqlite', '__construct'], ['ZipArchive', 'setPassword'],
          ['ZipArchive', 'setEncryptionName'], ['ZipArchive', 'setEncryptionIndex']] as [$c, $m]) {
    foreach ((new ReflectionMethod($c, $m))->getParameters() as $p) {
        $a = $p->getAttributes();
        if ($a) echo "$c::$m \$", $p->getName(), ' ', $a[0]->getName(), ' ', json_encode($a[0]->getArguments()), "\n";
    }
}
// ...so a stack trace redacts the password
function open($dsn) { return new PDO($dsn, 'user', 'hunter2'); }
try { open('nosuchdriver:x'); } catch (PDOException $e) {
    foreach ($e->getTrace() as $f) {
        echo $f['function'], ': ';
        foreach ($f['args'] ?? [] as $v) echo is_object($v) ? get_class($v) : var_export($v, true), ' ';
        echo "\n";
    }
}
--EXPECT--
PDO::__construct $password SensitiveParameter []
PDO::connect $password SensitiveParameter []
Pdo\Sqlite::__construct $password SensitiveParameter []
ZipArchive::setPassword $password SensitiveParameter []
ZipArchive::setEncryptionName $password SensitiveParameter []
ZipArchive::setEncryptionIndex $password SensitiveParameter []
__construct: 'nosuchdriver:x' 'user' SensitiveParameterValue 
open: 'nosuchdriver:x' 
