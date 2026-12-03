#include "dll.h"
#include <stdlib.h>

DoublyLinkedList *dll_create(void) {
    DoublyLinkedList *list = malloc(sizeof(DoublyLinkedList));
    if (!list) {
        return NULL;
    }
    list->head = NULL;
    list->tail = NULL;
    list->size = 0;
    return list;
}

void dll_destroy(DoublyLinkedList *list) {
    if (!list) {
        return;
    }
    DLLNode *curr = list->head;
    while (curr) {
        DLLNode *next = curr->next;
        free(curr);
        curr = next;
    }
    free(list);
}

DLLNode *dll_create_node(int key) {
    DLLNode *node = malloc(sizeof(DLLNode));
    if (!node) {
        return NULL;
    }
    node->key = key;
    node->freq = 1;
    node->bucket = NULL;
    node->prev = NULL;
    node->next = NULL;
    return node;
}

void dll_push_front(DoublyLinkedList *list, DLLNode *node) {
    if (!list || !node) {
        return;
    }
    node->prev = NULL;
    node->next = list->head;
    if (list->head) {
        list->head->prev = node;
    } else {
        list->tail = node;
    }
    list->head = node;
    list->size++;
}

void dll_remove_node(DoublyLinkedList *list, DLLNode *node) {
    if (!list || !node || list->size == 0) {
        return;
    }
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        list->head = node->next;
    }
    if (node->next) {
        node->next->prev = node->prev;
    } else {
        list->tail = node->prev;
    }
    node->prev = NULL;
    node->next = NULL;
    list->size--;
}

DLLNode *dll_pop_back(DoublyLinkedList *list) {
    if (!list || !list->tail) {
        return NULL;
    }
    DLLNode *node = list->tail;
    dll_remove_node(list, node);
    return node;
}

void dll_move_to_front(DoublyLinkedList *list, DLLNode *node) {
    if (!list || !node || list->head == node) {
        return;
    }
    dll_remove_node(list, node);
    dll_push_front(list, node);
}
