--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a PharData created with an alias refuses every alias after
--DESCRIPTION--
php keeps no alias for a PharData: getAlias() is NULL and the name it was
created with opens no url. But the archive's alias is no longer a temporary
one, so a later open in the same run that names any alias -- the very one it
was created with included -- is refused as an overload. One created without
an alias takes an alias at a later open like any archive whose alias is
temporary, and a Phar keeps the alias it was created with.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharsealed-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
$i = 0;
foreach ([['Phar', 'phar'], ['PharData', 'tar'], ['PharData', 'zip']] as [$cls, $ext]) {
    foreach ([false, true] as $named) {
        foreach (['keep', 'unset'] as $life) {
            foreach (['none', 'same', 'other'] as $re) {
                $i++;
                $mine = "mine$i";
                $alias = $named ? $mine : null;
                $again = ['none' => null, 'same' => $mine, 'other' => "other$i"][$re];
                echo "$cls ", $named ? 'named' : 'unnamed', " $life, reopen $re: ";
                try {
                    $o = new $cls("$d/a$i.$ext", 0, $alias);
                    $o['x'] = 'y';
                    if ($life === 'unset') unset($o);
                    $p = new $cls("$d/a$i.$ext", 0, $again);
                    $a = $p->getAlias();
                    echo "alias=", $a === null ? 'NULL' : rel(preg_replace('/\d+$/', '', $a));
                    echo " created-name=", var_export(@file_get_contents("phar://$mine/x"), true);
                    if ($again !== null) echo " reopen-name=", var_export(@file_get_contents("phar://$again/x"), true);
                    unset($p);
                } catch (Throwable $e) {
                    echo get_class($e), ": ", rel(preg_replace('/(mine|other|a)\d+/', '$1', $e->getMessage()));
                }
                unset($o);
                echo "\n";
            }
        }
    }
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
Phar unnamed keep, reopen none: alias=D/a1.phar created-name=false
Phar unnamed keep, reopen same: alias=D/a2.phar created-name='y' reopen-name='y'
Phar unnamed keep, reopen other: alias=D/a3.phar created-name=false reopen-name='y'
Phar unnamed unset, reopen none: alias=D/a4.phar created-name=false
Phar unnamed unset, reopen same: alias=D/a5.phar created-name='y' reopen-name='y'
Phar unnamed unset, reopen other: alias=D/a6.phar created-name=false reopen-name='y'
Phar named keep, reopen none: alias=mine created-name='y'
Phar named keep, reopen same: alias=mine created-name='y' reopen-name='y'
Phar named keep, reopen other: UnexpectedValueException: alias "other" is already used for archive "D/a.phar" cannot be overloaded with "D/a.phar"
Phar named unset, reopen none: alias=mine created-name='y'
Phar named unset, reopen same: alias=mine created-name='y' reopen-name='y'
Phar named unset, reopen other: UnexpectedValueException: alias "other" is already used for archive "D/a.phar" cannot be overloaded with "D/a.phar"
PharData unnamed keep, reopen none: alias=NULL created-name=false
PharData unnamed keep, reopen same: alias=NULL created-name='y' reopen-name='y'
PharData unnamed keep, reopen other: alias=NULL created-name=false reopen-name='y'
PharData unnamed unset, reopen none: alias=NULL created-name=false
PharData unnamed unset, reopen same: alias=NULL created-name='y' reopen-name='y'
PharData unnamed unset, reopen other: alias=NULL created-name=false reopen-name='y'
PharData named keep, reopen none: alias=NULL created-name=false
PharData named keep, reopen same: UnexpectedValueException: alias "mine" is already used for archive "D/a.tar" cannot be overloaded with "D/a.tar"
PharData named keep, reopen other: UnexpectedValueException: alias "other" is already used for archive "D/a.tar" cannot be overloaded with "D/a.tar"
PharData named unset, reopen none: alias=NULL created-name=false
PharData named unset, reopen same: UnexpectedValueException: alias "mine" is already used for archive "D/a.tar" cannot be overloaded with "D/a.tar"
PharData named unset, reopen other: UnexpectedValueException: alias "other" is already used for archive "D/a.tar" cannot be overloaded with "D/a.tar"
PharData unnamed keep, reopen none: alias=NULL created-name=false
PharData unnamed keep, reopen same: alias=NULL created-name='y' reopen-name='y'
PharData unnamed keep, reopen other: alias=NULL created-name=false reopen-name='y'
PharData unnamed unset, reopen none: alias=NULL created-name=false
PharData unnamed unset, reopen same: alias=NULL created-name='y' reopen-name='y'
PharData unnamed unset, reopen other: alias=NULL created-name=false reopen-name='y'
PharData named keep, reopen none: alias=NULL created-name=false
PharData named keep, reopen same: UnexpectedValueException: alias "mine" is already used for archive "D/a.zip" cannot be overloaded with "D/a.zip"
PharData named keep, reopen other: UnexpectedValueException: alias "other" is already used for archive "D/a.zip" cannot be overloaded with "D/a.zip"
PharData named unset, reopen none: alias=NULL created-name=false
PharData named unset, reopen same: UnexpectedValueException: alias "mine" is already used for archive "D/a.zip" cannot be overloaded with "D/a.zip"
PharData named unset, reopen other: UnexpectedValueException: alias "other" is already used for archive "D/a.zip" cannot be overloaded with "D/a.zip"
