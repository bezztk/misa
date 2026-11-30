DELETE FROM context_entities assignment
USING systemtasks task
WHERE assignment.entity_id = task.entity_id AND task.domain_node_id IS NOT NULL;
