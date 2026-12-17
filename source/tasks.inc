U0 TaskQueIns(CTask *task,CTask *pred)
{//Insert a task in the scheduler running task queue.
//You have no business with this, probably.
  CTask *last;


  if (!pred) pred=Fs;
  last=pred->last_task;
  last->next_task=pred->last_task=task;
  task->last_task=last;
  task->next_task=pred;

}U0 TaskQueRem(CTask *task)
{//Remove a task from the scheduler running task queue.
//Use $LK,"Suspend",A="MN:Suspend"$().
  CTask *next,*last;


  next=task->next_task;
  last=task->last_task;
  last->next_task=next;
  next->last_task=last;

}