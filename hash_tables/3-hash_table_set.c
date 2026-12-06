#include <stdlib.h>
#include <string.h>
#include "hash_tables.h"

/**
 * create_hash_node - creates and inserts a hash node
 * @ht: pointer to the hash table
 * @index: index of the bucket
 * @key: key of the new node
 * @value: value of the new node
 *
 * Return: 1 on success, or 0 on failure
 */
static int create_hash_node(hash_table_t *ht, unsigned long int index,
			    const char *key, const char *value)
{
	hash_node_t *node;

	node = malloc(sizeof(hash_node_t));
	if (!node)
		return (0);

	node->key = strdup(key);
	if (!node->key)
	{
		free(node);
		return (0);
	}

	node->value = strdup(value);
	if (!node->value)
	{
		free(node->key);
		free(node);
		return (0);
	}

	node->next = ht->array[index];
	ht->array[index] = node;

	return (1);
}

/**
 * hash_table_set - adds or updates an element in a hash table
 * @ht: pointer to the hash table
 * @key: key of the element
 * @value: value associated with the key
 *
 * Return: 1 on success, or 0 on failure
 */
int hash_table_set(hash_table_t *ht, const char *key, const char *value)
{
	unsigned long int index;
	hash_node_t *node;
	char *new_value;

	if (!ht || !ht->array || !ht->size || !key || !*key || !value)
		return (0);

	index = key_index((const unsigned char *)key, ht->size);
	node = ht->array[index];

	while (node)
	{
		if (strcmp(node->key, key) == 0)
		{
			new_value = strdup(value);
			if (!new_value)
				return (0);

			free(node->value);
			node->value = new_value;
			return (1);
		}
		node = node->next;
	}

	return (create_hash_node(ht, index, key, value));
}
