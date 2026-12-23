/*
 * Fallback for analysing and testing on hosts without libhybris, found
 * through -idirafter so that a real header always takes precedence.
 */
#ifndef HYBRIS_PROPERTIES_STUB_H
#define HYBRIS_PROPERTIES_STUB_H

#define PROP_NAME_MAX 32
#define PROP_VALUE_MAX 92

int property_get(const char* key, char* value, const char* default_value);

#endif /* HYBRIS_PROPERTIES_STUB_H */
