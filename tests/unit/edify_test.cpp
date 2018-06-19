/*
 * Copyright (C) 2018 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gtest/gtest.h>

#include "edify/expr.h"

TEST(EdifyTest, Value) {
  ASSERT_FALSE(Value());

  Value v1(Value::Type::STRING, "foo");
  ASSERT_TRUE(v1);
  ASSERT_EQ("foo", v1.data);
  ASSERT_EQ(Value::Type::STRING, v1.type);

  Value v2(Value::Type::BLOB, "bar");
  ASSERT_TRUE(v2);
  ASSERT_EQ("bar", v2.data);
  ASSERT_EQ(Value::Type::BLOB, v2.type);
}
