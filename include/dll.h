#ifndef DLL_H
#define DLL_H

#include <stddef.h>

typedef struct DLLNode {
    int key;
    size_t freq;
    void *bucket;
    struct DLLNode *prev;
    struct DLLNode *next;
} DLLNode;

typedef struct DoublyLinkedList {
    DLLNode *head;
    DLLNode *tail;
    size_t size;
} DoublyLinkedList;

/**
 * Allocate and initialize an empty doubly linked list.
 */
DoublyLinkedList *dll_create(void);

/**
 * Free all nodes in the list and the list structure itself.
 */
void dll_destroy(DoublyLinkedList *list);

/**
 * Allocate a new node with the given key (freq initialized to 1).
 */
DLLNode *dll_create_node(int key);

/**
 * Insert an existing node at the front (head) of the list in O(1).
 */
void dll_push_front(DoublyLinkedList *list, DLLNode *node);

/**
 * Unlink a node from the list in O(1) without freeing it.
 */
void dll_remove_node(DoublyLinkedList *list, DLLNode *node);

/**
 * Unlink and return the back (tail) node in O(1), or NULL if empty.
 */
DLLNode *dll_pop_back(DoublyLinkedList *list);

/**
 * Move an existing node in the list to the front (head) in O(1).
 */
void dll_move_to_front(DoublyLinkedList *list, DLLNode *node);

#endif /* DLL_H */
