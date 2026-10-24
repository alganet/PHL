--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
JSON_THROW_ON_ERROR leaves json_last_error() untouched, on success and on the failure it throws for
--FILE--
<?php
/* Under JSON_THROW_ON_ERROR php leaves json_last_error() exactly as it was --
 * not reset by a success, not set by the failure it throws for -- unless
 * json_encode() also gets JSON_PARTIAL_OUTPUT_ON_ERROR, which turns the throw
 * off and the error state back on. */
json_decode('[1,');
echo json_last_error(), ' ';
json_encode([1], JSON_THROW_ON_ERROR);
echo json_last_error(), ' ';
json_decode('[1]', false, 512, JSON_THROW_ON_ERROR);
echo json_last_error(), ' ';
try { json_decode('{', false, 512, JSON_THROW_ON_ERROR); } catch (JsonException $jtE) { echo 'X', $jtE->getCode(), ' '; }
echo json_last_error(), ' ';
try { json_decode('', false, 512, JSON_THROW_ON_ERROR); } catch (JsonException $jtE) { echo 'X', $jtE->getCode(), ' '; }
echo json_last_error(), "\n";
json_encode([1]);
echo json_last_error(), ' ';
try { json_encode("\xC3", JSON_THROW_ON_ERROR); } catch (JsonException $jtE) { echo 'X', $jtE->getCode(), ' '; }
echo json_last_error(), ' ';
var_dump(json_encode("\xC3", JSON_THROW_ON_ERROR | JSON_PARTIAL_OUTPUT_ON_ERROR));
echo json_last_error(), ' ';
try { json_decode('[1]', false, 0, JSON_THROW_ON_ERROR); } catch (ValueError $jtE) { echo 'V '; }
echo json_last_error(), "\n";
?>
--EXPECT--
4 4 4 X4 4 X4 4
0 X5 0 string(4) "null"
5 V 5
