--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\XMLDocument::$xmlVersion writes only 1.0 or 1.1; the 2004 document takes any string
--FILE--
<?php
$d = Dom\XMLDocument::createEmpty();
foreach (['1.0', '1.1', '1.2', '0.1', '2.0', '1', '', '1.0 ', 'abc', "1.0\0", '1.10', '1.01'] as $v) {
  try { $d->xmlVersion = $v; echo var_export($v, true), " -> ", var_export($d->xmlVersion, true), "\n"; } catch (Throwable $e) { echo var_export($v, true), " ", get_class($e), "(", $e->getCode(), "): ", $e->getMessage(), " now ", var_export($d->xmlVersion, true), "\n"; }
}
$o = new DOMDocument;
foreach (['1.2', '0.1', '', 'abc'] as $v) { try { $o->xmlVersion = $v; echo "legacy ", var_export($v, true), " -> ", var_export($o->xmlVersion, true), "\n"; } catch (Throwable $e) { echo "legacy ", get_class($e), ": ", $e->getMessage(), "\n"; } }
foreach (['1.2', '', 'abc'] as $v) { try { $o->version = $v; echo "legacy version ", var_export($v, true), " -> ", var_export($o->version, true), "\n"; } catch (Throwable $e) { echo "legacy version ", get_class($e), ": ", $e->getMessage(), "\n"; } }

foreach ([null, 1.1, 1, true, [], new stdClass] as $v) {
  try { $d->xmlVersion = $v; echo var_export($v, true), " -> ", var_export($d->xmlVersion, true), "\n"; } catch (Throwable $e) { echo get_debug_type($v), " ", get_class($e), ": ", $e->getMessage(), "\n"; }
}

foreach ([null, []] as $v) { try { $o->xmlVersion = $v; echo "legacy ", var_export($o->xmlVersion, true), "\n"; } catch (Throwable $e) { echo "legacy ", get_class($e), ": ", $e->getMessage(), "\n"; } }
--EXPECT--
'1.0' -> '1.0'
'1.1' -> '1.1'
'1.2' ValueError(0): Invalid XML version now '1.1'
'0.1' ValueError(0): Invalid XML version now '1.1'
'2.0' ValueError(0): Invalid XML version now '1.1'
'1' ValueError(0): Invalid XML version now '1.1'
'' ValueError(0): Invalid XML version now '1.1'
'1.0 ' ValueError(0): Invalid XML version now '1.1'
'abc' ValueError(0): Invalid XML version now '1.1'
'1.0' . "\0" . '' ValueError(0): Invalid XML version now '1.1'
'1.10' ValueError(0): Invalid XML version now '1.1'
'1.01' ValueError(0): Invalid XML version now '1.1'
legacy '1.2' -> '1.2'
legacy '0.1' -> '0.1'
legacy '' -> ''
legacy 'abc' -> 'abc'
legacy version '1.2' -> '1.2'
legacy version '' -> ''
legacy version 'abc' -> 'abc'
null TypeError: Cannot assign null to property Dom\XMLDocument::$xmlVersion of type string
1.1 -> '1.1'
int ValueError: Invalid XML version
bool ValueError: Invalid XML version
array TypeError: Cannot assign array to property Dom\XMLDocument::$xmlVersion of type string
stdClass TypeError: Cannot assign stdClass to property Dom\XMLDocument::$xmlVersion of type string
legacy ''
legacy TypeError: Cannot assign array to property DOMDocument::$xmlVersion of type ?string
